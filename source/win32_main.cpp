/** This is the main entry point to the engine on Windows. How it starts is common: engine_main.cpp. */

#include "includes.h"

int main(int arg_num, char** args)
{
	return EngineMain(arg_num, args);
}

#include "win32_crt.cpp"
