#ifndef LUAU_EMBED_H
#define LUAU_EMBED_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct le_vm le_vm;
typedef struct lua_State lua_State;
typedef double (*le_binary_fn)(double, double);
/* Single-threaded. Callbacks must not throw or reenter the VM.
   Status functions return 0 on success. Error buffers are optional. */
le_vm* le_create(void);
/* Caller-owned, one per VM, valid through le_destroy. VM allocator bytes only. */
typedef struct le_memory { size_t current, peak; } le_memory;
le_vm* le_create_tracked(le_memory* memory);
void le_destroy(le_vm* vm);
int le_register(le_vm*, const char* name, le_binary_fn);
int le_set_number(le_vm*, const char* name, double);
int le_get_number(le_vm*, const char* name, double*);
int le_set_bool(le_vm*, const char* name, int);
int le_get_bool(le_vm*, const char* name, int*);
int le_set_string(le_vm*, const char* name, const char*);
/* C strings only. Fails if the result contains NUL or does not fit. */
int le_get_string(le_vm*, const char* name, char* out, size_t capacity);
/* Load replaces any pending chunk, even on failure. Run consumes it.
   Pass NULL for result to ignore the return value, otherwise it must be numeric. */
#ifndef LE_BYTECODE_ONLY
int le_load(le_vm*, const char* source, size_t length, char* error, size_t capacity);
#endif
/* Trusted binary output from the matching luau-compile. Borrowed during load. */
int le_load_bytecode(le_vm*, const char* bytes, size_t length, char* error, size_t capacity);
/* Same loader for a caller-owned state with its own allocator and sandbox (the script manager).
   Checks the version byte like le_load_bytecode; leaves the chunk on the stack. */
int le_load_bytecode_state(lua_State* state, const char* chunkname, const char* bytes, size_t length,
                           char* error, size_t capacity);
int le_run(le_vm*, double* result, char* error, size_t capacity);
int le_tick(le_vm*, double dt, double* result, char* error, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
