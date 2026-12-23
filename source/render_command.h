/* date = February 22nd 2026 8:29 pm */




// Engine Thread is the one that writes and the Render Thread is the one that read the buffers from the game thread.

/*
 * Command based architecture to execute on the render thread from the game thread. In this caset the only way we can 
 * modify the render thead memory is by sending commands to the render thread though the mailing system.
*/

typedef void (*command_t)(void*/*user data*/);

#define RENDER_COMMAND_ARGS_MAX_SIZE 128
struct render_command_t
{
	command_t command;
	void* user_data;
};

// Loading a full level goes in one frame: a command per component (128 actors x 4), its meshes and its textures.
#define RENDER_COMMAND_BUFFER_NUM 2

/*
 * Each command buffer goes through these states. Only the owner of a state moves it to the next one,
 * always with an atomic operation, so the two threads never touch the same buffer at the same time:
 *
 *   Free --(engine: assign)--> Writing --(engine: return)--> Ready --(render: take)--> Processing --(render: free)--> Free
 *
 * A Writing buffer that ends with no commands goes straight back to Free.
 */
enum enum_mailbox_buffer_state : s32
{
	MailboxBufferState_Free = 0,
	MailboxBufferState_Writing,
	MailboxBufferState_Ready,
	MailboxBufferState_Processing,
};

// Game thread will write to this and the render thread is the consumer.
struct render_mailbox_t
{	
	render_command_t *command_buffer[RENDER_COMMAND_BUFFER_NUM];
	u32 command_current[RENDER_COMMAND_BUFFER_NUM];
	u32 command_max;
	
	volatile s32 buffer_state[RENDER_COMMAND_BUFFER_NUM]; // enum_mailbox_buffer_state
	
	// Order in which the buffers were published, so the render thread processes them strictly in order.
	u32 buffer_sequence[RENDER_COMMAND_BUFFER_NUM];
	u32 next_sequence;               // engine thread only: sequence for the next published buffer
	u32 next_sequence_to_process;    // render thread only: the only sequence it is allowed to take
	
	arena_t buffer_memory[RENDER_COMMAND_BUFFER_NUM];
};

struct reserver_t
{
	s32 id;
};

/** command_max: commands a frame (limits.max_render_commands of the configuration). */
global_f void
RenderMailBoxInit(render_mailbox_t *mailbox, arena_t *arena, u32 command_max)
{
	mailbox->command_max = command_max;
	mailbox->next_sequence = 0;
	mailbox->next_sequence_to_process = 0;
	
	for(u32 idx = 0; idx < RENDER_COMMAND_BUFFER_NUM; ++idx)
	{
		mailbox->command_current[idx] = 0;
		mailbox->buffer_state[idx] = MailboxBufferState_Free;
		mailbox->buffer_sequence[idx] = 0;
		mailbox->command_buffer[idx] = (render_command_t*)push_size(arena, sizeof(render_command_t) * command_max);
		mailbox->buffer_memory[idx] = push_arena(arena, command_max * RENDER_COMMAND_ARGS_MAX_SIZE);
	}
}

global_f void*
RenderMailBoxRequestArgsMemory(reserver_t *reserver, u32 size)
{
	if(reserver->id < 0)
	{
		LOG(LogRenderCommands, Error, "RenderMailBoxRequestArgsMemory: reserver does not own a buffer.");
		return 0;
	}
	
	arena_t *buffer_arena = &g_render_mailbox->buffer_memory[reserver->id];
	return push_size(buffer_arena, size);	
}

global_f void
RenderMailBoxCommitCommand(reserver_t *reserver, render_command_t *command)
{
	if(reserver->id < 0)
	{
		LOG(LogRenderCommands, Error, "RenderMailBoxCommitCommand: reserver does not own a buffer.");
		return;
	}
	
	u32 reserver_id = (u32)reserver->id;
	render_command_t *command_buffer = g_render_mailbox->command_buffer[reserver_id];
	u32* command_current = &g_render_mailbox->command_current[reserver_id];
	
	if(*command_current >= g_render_mailbox->command_max)
	{
		// Dropping a command means the render thread state gets out of sync with the game, make it loud.
		LOG(LogRenderCommands, Error, "RenderMailBoxCommitCommand: command buffer full (%u commands), command DROPPED.", g_render_mailbox->command_max);
		return;
	}
	
	command_buffer[(*command_current)++] = *command;	
}

/** If the engine has a buffer to write commands in this frame. When the render thread is late with all of them there is none, and what is
 * sent is lost: who can wait (a picture of the editor) asks first. */
inline b32
RendererCanSendCommands()
{
	return g_engine_reserver && (g_engine_reserver->id >= 0);
}

/** Engine thread, while it owns the mailbox: command runs in the render thread with a copy of args. False if it was lost (no
 * buffer, or a full one: already logged) and it will never run. */
global_f b32
RendererSendCommand(command_t command, void *args, u32 args_size)
{
	s32 buffer = g_engine_reserver->id;
	if(buffer < 0)
	{
		LOG(LogRenderCommands, Error, "RendererSendCommand: the engine does not own a buffer, command DROPPED.");
		return false;
	}
	if(g_render_mailbox->command_current[buffer] >= g_render_mailbox->command_max)
	{
		LOG(LogRenderCommands, Error, "RendererSendCommand: command buffer full (%u commands), command DROPPED.", g_render_mailbox->command_max);
		return false;
	}
	render_command_t render_command = {};
	render_command.command = command;
	render_command.user_data = RenderMailBoxRequestArgsMemory(g_engine_reserver, args_size);
	bytes_copy(render_command.user_data, args, args_size);
	RenderMailBoxCommitCommand(g_engine_reserver, &render_command);
	return true;
}

/** Engine thread: takes a Free buffer to write this frame's commands into. */
global_f bool 
RenderMailBoxAsignReserver(reserver_t *reserver)
{
	render_mailbox_t *mailbox = g_render_mailbox;
	
	for(u32 idx = 0; idx < RENDER_COMMAND_BUFFER_NUM; ++idx)
	{
		s32 previous = PlatformAtomicCompareExchange(&mailbox->buffer_state[idx], MailboxBufferState_Writing, MailboxBufferState_Free);
		if(previous == MailboxBufferState_Free)
		{
			reserver->id = (s32)idx;
			return true;
		}
	}
	
	// With the frame sync the render thread is at most one frame behind, so this should not happen.
	LOG(LogRenderCommands, Error, "RenderMailBoxAsignReserver: no free command buffer, this frame's render commands are lost.");
	reserver->id = -1;
	return false;
}

/** Engine thread: publishes the buffer to the render thread. */
global_f void
RenderMailBoxReturnReserver(reserver_t *reserver)
{
	if(reserver->id < 0)
	{
		return;
	}
	
	render_mailbox_t *mailbox = g_render_mailbox;
	u32 idx = (u32)reserver->id;
	
	if(mailbox->command_current[idx] > 0)
	{
		mailbox->buffer_sequence[idx] = mailbox->next_sequence++;
		
		// The atomic is a full barrier: commands and their args are visible before the Ready state.
		PlatformAtomicExchange(&mailbox->buffer_state[idx], MailboxBufferState_Ready);
	}
	else
	{
		reset_arena(&mailbox->buffer_memory[idx]);
		PlatformAtomicExchange(&mailbox->buffer_state[idx], MailboxBufferState_Free);
	}
	
	reserver->id = -1;
}

/** Render thread: takes the buffer with the next sequence, and only that one.
 *
 * Picking "the oldest Ready buffer" is not enough: the scan checks the buffers one by one, and the
 * engine can publish frame N (in a buffer already checked) and frame N+1 (in one not checked yet)
 * during the scan, so N+1 would run before N. Asking for an exact sequence makes that impossible:
 * if N is not Ready yet, nothing is taken, even if N+1 is. */
internal_f bool
RenderMailBoxTakeReadyBuffer(reserver_t *out_reserver)
{	
	render_mailbox_t* mailbox = g_render_mailbox;
	out_reserver->id = -1;
	
	for(u32 idx = 0; idx < RENDER_COMMAND_BUFFER_NUM; ++idx)
	{
		if(PlatformAtomicLoad(&mailbox->buffer_state[idx]) != MailboxBufferState_Ready)
		{
			continue;
		}
		
		// The atomic load above is a barrier: the sequence written before Ready is visible here.
		if(mailbox->buffer_sequence[idx] != mailbox->next_sequence_to_process)
		{
			continue;
		}
		
		// Only the render thread moves Ready -> Processing, so this cannot fail, but we keep the state machine explicit.
		s32 previous = PlatformAtomicCompareExchange(&mailbox->buffer_state[idx], MailboxBufferState_Processing, MailboxBufferState_Ready);
		if(previous != MailboxBufferState_Ready)
		{
			return false;
		}
		
		++mailbox->next_sequence_to_process;
		out_reserver->id = (s32)idx;
		return true;
	}
	
	return false;
}

/** Render thread: clears the buffer and gives it back to the engine thread. */
internal_f void
RenderMailBoxFreeReserver(reserver_t *reserver)
{
	if(reserver->id < 0)
	{
		return;
	}
	
	render_mailbox_t *mailbox =  g_render_mailbox;
	u32 idx = (u32)reserver->id;
	
	// Everything is cleared BEFORE the buffer becomes Free, otherwise the engine could start writing
	// into an arena we are about to reset.
	mailbox->command_current[idx] = 0;
	reset_arena(&mailbox->buffer_memory[idx]);
	PlatformAtomicExchange(&mailbox->buffer_state[idx], MailboxBufferState_Free);
	
	reserver->id = -1;
}

/** Render thread: runs every Ready buffer, oldest first. */
global_f void
RenderMailBoxProcessCommands()
{
	TRACE(RenderMailBoxProcessCommands);
	reserver_t reserver;
	while(RenderMailBoxTakeReadyBuffer(&reserver))
	{
		u32 idx = (u32)reserver.id;
		render_mailbox_t *mailbox = g_render_mailbox;		
		render_command_t *command_buffer = mailbox->command_buffer[idx];
		u32 commands_num = mailbox->command_current[idx];
		
		for(u32 command_idx = 0; command_idx < commands_num; ++command_idx)
		{
			render_command_t command = command_buffer[command_idx];
			command.command(command.user_data);
		}
		
		RenderMailBoxFreeReserver(&reserver);
	}
}
