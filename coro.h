#ifndef CORO3_H
#define CORO3_H

#include <stdbool.h>

typedef struct coroutine coroutine_t;
coroutine_t* coro_spawn   (void (*fn)(void*), void*);
void         coro_yield   (coroutine_t*);
void         coro_release (coroutine_t*);
bool         coro_finished(coroutine_t const*);
bool         coro_active  (coroutine_t const*);

#endif//CORO3_H
#ifdef  CORO3_IMPLEMENTATION
#undef  CORO3_IMPLEMENTATION

#include <stdlib.h>
#include <threads.h>
#include <assert.h>
#include <sys/mman.h>

struct coroutine {
	void* rsp;
	void* base;
	size_t size;
	bool active;
	bool finished;
};

static thread_local void*               thread_rsp = NULL;
static thread_local coroutine_t* current_coroutine = NULL;
static void _coro_return_into(void* rsp, void** save);
static void _coro_die();

bool coro_finished(coroutine_t const* coro) {
	return coro && coro->finished;
}

bool coro_active(coroutine_t const* coro) {
	return coro && coro->active;
}

void coro_release(coroutine_t* coro) {
	if (coro == NULL)
		return;
	assert(coro->active == false);
	assert(coro->finished == true);
	munmap(coro->base, coro->size);
	*coro = (coroutine_t) {0};
	free(coro);
}

coroutine_t* coro_spawn(void(*fn)(void*), void* dat) {
	static const int prot = PROT_READ   | PROT_WRITE;
	static const int flag = MAP_PRIVATE | MAP_ANONYMOUS | MAP_GROWSDOWN;
	static const int size = 1 << 20;

	void* base = mmap(NULL, size, prot, flag, -1, 0);
	void** rsp = base;
	*(--rsp) = _coro_die;
	*(--rsp) = fn;
	*(--rsp) = dat; // %rdi
	*(--rsp) = 0;   // %rbp
	*(--rsp) = 0;   // %rbx
	*(--rsp) = 0;   // %r12
	*(--rsp) = 0;   // %r13
	*(--rsp) = 0;   // %r14
	*(--rsp) = 0;   // %r15	
	*(--rsp) = 0;   // $pad

	coroutine_t *ptr = malloc(sizeof(*ptr));
	*ptr = (coroutine_t) {.rsp = rsp, .base = base, .size = size, 0};
	return ptr;
}

__attribute__((naked))
void _coro_die() {
	static void* discard[16] = {0};

	coroutine_t* coro = current_coroutine;	
	assert(coro);
	assert(coro->active);
	assert(coro->finished == false);
	coro->active = false;
	coro->finished = true;
	current_coroutine = NULL;
	_coro_return_into(thread_rsp, &discard[8]);
}

void coro_yield(coroutine_t* coro) {
	void **checkpoint;
	void  *rsp;
	if (coro) {
		assert(coro->active == false);
		assert(coro->finished == false);
		rsp = coro->rsp;
		if (current_coroutine) {
			assert(current_coroutine->active);
			current_coroutine->active = false;
			checkpoint = &current_coroutine->rsp;
		} else {
			checkpoint = &thread_rsp;
		}
		current_coroutine = coro;
		current_coroutine->active = true;
	} else if (current_coroutine) {
		assert(current_coroutine->active);
		rsp = thread_rsp; 
		checkpoint = &current_coroutine->rsp;
		current_coroutine->active = false;
		current_coroutine = NULL;
	} else {
		return;
	}

	_coro_return_into(rsp, checkpoint);
}

__attribute__((naked))
void _coro_return_into(void* rsp, void** checkpoint) {
	(void) rsp; (void) checkpoint;
	__asm__("push %rdi");
	__asm__("push %rbp");
	__asm__("push %rbx");
	__asm__("push %r12");
	__asm__("push %r13");
	__asm__("push %r14");
	__asm__("push %r15");
	__asm__("push $777");
	__asm__("mov  %rsp, (%rsi)");
	__asm__("mov  %rdi,  %rsp");
	__asm__("pop  %r15");
	__asm__("pop  %r15");
	__asm__("pop  %r14");
	__asm__("pop  %r13");
	__asm__("pop  %r12");
	__asm__("pop  %rbx");
	__asm__("pop  %rbp");
	__asm__("pop  %rdi");

	__asm__("ret");
}

#endif//CORO3_IMPLEMENTATION
