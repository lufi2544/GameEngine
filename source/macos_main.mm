
/** This is the main entry point to the engine on macOS. How it starts is common: engine_main.cpp. Only the system's headers go
 * first. */

#include "macos_includes.h" // before the engine: mayorana.h defines words these headers use

#include "includes.h"

int main(int arg_num, char** args)
{
	// What Cocoa hands out "autoreleased" outside the frames' own pools (the window, the first events) is let go here.
	@autoreleasepool
	{
		return EngineMain(arg_num, args);
	}
}
