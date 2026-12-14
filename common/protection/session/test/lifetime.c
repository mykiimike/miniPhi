/* Two sessions in one domain. The scheduler, policy and pool are real. */
#include <assert.h>
#define MP_HOST_TASK
#define SUPPORT_COMMON_PROCESS
#define SUPPORT_COMMON_DOMAIN
#define SUPPORT_COMMON_USER
#define SUPPORT_COMMON_ACCESS
#define SUPPORT_COMMON_SESSION
#define SUPPORT_COMMON_MEM
#define MP_MEM_CHUNK 32
#define MP_MEM_SIZE 512
#define KPANIC_MEM_SIZE 1
#define KPANIC_MEM_OOM 2
#define KPANIC_MEM_CORRUPT 3
#include <mp.h>
void mp_kernel_panic(mp_kernel_t *kernel, int error) {
	(void)kernel;
	(void)error;
	assert(0);
}
void test_printk(const char *fmt, ...) { (void)fmt; }

#include <system/task/task.c>
#include <system/task/sched/coop.c>
#include <system/task/sched/priority.c>
#include <system/task/sched/preempt.c>
#include <system/mem/mem.c>
#include <system/process/process.c>
#include <system/process/memory.c>
#include <protection/domain/domain.c>
#include <protection/user/user.c>
#include <protection/access/access.c>
#include "../session.c"

static mp_kernel_t kernel;
static mp_domain_t domain;
static mp_user_t user;
static mp_session_t a, b;
static int *private, *shared, *collective;
static int opened, stopping, closed, checked;

static void notify(mp_process_t *process, mp_process_event_t event) {
	assert(!mp_task_cpu_locked());
	assert(process == &a.process || process == &b.process);
	switch(event) {
	case MP_PROCESS_OPENED: opened++; break;
	case MP_PROCESS_STOPPING: stopping++; break;
	case MP_PROCESS_CLOSED: closed++; break;
	}
}

static int used(void) {
	mp_mem_state_t state;
	mp_mem_state(&state);
	return(state.used);
}

static MP_TASK(peer) {
	assert(mp_domain_current() == &domain && mp_user_current() == &user);
	assert(mp_access_check(1) && !mp_access_check(3));
	assert(!mp_free(private));
	assert(*collective == 3);
	if(task->process == &a.process) {
		assert(*shared == 2);
		*shared = 42;
	}
	else {
		assert(!mp_free(shared));
		assert(!mp_session_revoke(&a));
	}
	checked++;
	task->signal = MP_TASK_SIG_DEAD;
}

static MP_TASK(producer) {
	if(task->signal == MP_TASK_SIG_STOP) {
		assert(!mp_access_check(1) && !mp_process_alloc(4));
		assert(*private == 1 && *shared == 42);
		task->signal = MP_TASK_SIG_DEAD;
		return;
	}
	assert(mp_access_check(1) && !mp_access_check(2) && !mp_access_check(4));
	assert(!mp_access_check(8) && !mp_access_check(0));
	private = mp_task_alloc(sizeof(int));
	shared = mp_process_alloc(sizeof(int));
	collective = mp_domain_alloc(sizeof(int));
	assert(private && shared && collective);
	*private = 1;
	*shared = 2;
	*collective = 3;
	assert(mp_free(mp_task_alloc(4)));
	assert(!mp_task_alloc(MP_MEM_CHUNK + 1));
	assert(mp_task_create(task->handler, "peer", peer, NULL, 1));
	mp_task_signal(task, MP_TASK_SIG_SLEEP);
}

static MP_TASK(disabled) {
	assert(!mp_access_check(1) && !mp_task_alloc(4));
	assert(!mp_task_create(task->handler, "denied", peer, NULL, 1));
	task->signal = MP_TASK_SIG_DEAD;
}

int main(void) {
	mp_task_handler_t *hdl = &kernel.tasks;
	mp_process_spec_t spec = {
		.name = "client", .onEvent = notify, .domain = &domain, .rights = 7,
	};
	mp_task_init(&kernel, hdl);
	assert(mp_mem_erase(&kernel));
	mp_process_boot(&kernel);
	assert(!mp_access_check(1) && !mp_task_alloc(4));
	assert(mp_domain_init(&domain, "shared", 13));
	assert(mp_user_init(&user, "guest", 11));
	assert(!mp_session_open(&kernel, &a, &spec, "test", NULL));
	spec.user = &user;
	assert(mp_session_open(&kernel, &a, &spec, "usb", NULL));
	assert(mp_session_open(&kernel, &b, &spec, "web", "localhost"));
	assert(opened == 2 && domain.refs == 2 && !mp_domain_fini(&kernel, &domain));
	assert(mp_task_create_in(hdl, &a.process, "producer", producer, NULL, 0));
	mp_task_tick(hdl);
	assert(used() == 3 && a.process.tasks == 2);
	assert(mp_task_create_in(hdl, &b.process, "remote", peer, NULL, 0));
	mp_test_clock(1);
	mp_task_tick(hdl);
	assert(checked == 2 && used() == 3);
	assert(!mp_session_close(&a) && stopping == 1 && !closed);
	assert(!mp_task_create_in(hdl, &a.process, "closed", peer, NULL, 0));
	mp_task_tick(hdl);
	assert(used() == 2 && !a.process.tasks);
	assert(mp_session_close(&a) && stopping == 1 && closed == 1 && used() == 1);
	assert(!mp_session_close(&a) && domain.refs == 1);
	assert(mp_task_create_in(hdl, &b.process, "disabled", disabled, NULL, 0));
	mp_user_disable(&user);
	assert(!mp_user_init(&user, "other", ~0UL));
	mp_task_tick(hdl);
	assert(mp_session_close(&b) && stopping == 2 && closed == 2);
	assert(mp_user_init(&user, "other", ~0UL));
	assert(mp_domain_fini(&kernel, &domain) && !used());
	mp_task_fini(hdl);
	mp_process_shutdown(&kernel);
	return(0);
}
