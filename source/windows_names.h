/* date = December 24th 2026 */

/* windows.h (mayorana.h brings it) defines near and far as nothing, left from 16 bit Windows: a variable with that name
 * disappears, only when compiling on Windows. Here they are words again. NEAR and FAR are used by the system's own headers
 * (the ones included later too) and expand to those two: they become nothing by themselves.
 * small is the same story: the whole windows.h (the one the tests include) brings rpcndr.h, where it is char.
 * After mayorana.h, in each translation unit that uses the names. */

#ifdef _WINDOWS
#undef near
#undef far
#undef NEAR
#undef FAR
#undef small
#define NEAR
#define FAR
#endif // _WINDOWS
