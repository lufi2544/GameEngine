/* Read by the reflection tests: an engine's subsystems. */

MY_ENUM(Subsystems, Given=Config)
enum enum_tests_subsystem : u32
{
	Subsystem_StringTable,
	Subsystem_Config, // given

	Subsystem_Num
};
