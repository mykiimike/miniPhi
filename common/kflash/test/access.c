/* Exercise the real store with two RAM pages and no login or shell. */
#include <assert.h>
#define MP_HOST_TASK
#define SUPPORT_COMMON_PROCESS
#define SUPPORT_COMMON_ACCESS
#define SUPPORT_COMMON_DOMAIN
#define SUPPORT_COMMON_KFLASH
#define MP_FLASH_PAGE_SIZE 128
#define MP_FLASH_ORIGIN 0
#define PHI_BUILD_FLASH (2 * MP_FLASH_PAGE_SIZE)
typedef unsigned long mp_flash_addr_t;
typedef struct {
	mp_flash_addr_t base;
	unsigned char bytes[MP_FLASH_PAGE_SIZE];
} mp_flash_t;
#include <mp.h>

static int writes;
static mp_kernel_t kernel;
static mp_flash_addr_t mp_flash_image_end(void) { return(0); }
static int mp_flash_init(mp_flash_t *bank, mp_flash_addr_t base, unsigned int size) {
	bank->base = base;
	return(size == sizeof(bank->bytes));
}
static int mp_flash_erase(mp_flash_t *bank) {
	memset(bank->bytes, 0xff, sizeof(bank->bytes));
	return(TRUE);
}
static void mp_flash_read(mp_flash_t *bank, unsigned int at, unsigned int size, void *out) {
	assert(at + size <= sizeof(bank->bytes));
	memcpy(out, bank->bytes + at, size);
}
static int mp_flash_program(mp_flash_t *bank, unsigned int at, unsigned int size, const void *in) {
	assert(at + size <= sizeof(bank->bytes));
	memcpy(bank->bytes + at, in, size);
	writes++;
	return(TRUE);
}
void test_printk(const char *fmt, ...) { (void)fmt; }
#include <system/task/task.c>
#include <system/task/sched/coop.c>
#include <system/process/process.c>
#include <protection/domain/domain.c>
#include <protection/access/access.c>
#include "../kflash.c"

static MP_TASK(writer) {
	assert(mp_kflash_set_bool(&kernel, "flag", YES));
	task->signal = MP_TASK_SIG_DEAD;
}

static MP_TASK(reader) {
	int before = writes;
	assert(!mp_kflash_set_bool(&kernel, "flag", NO));
	assert(!mp_kflash_set_bool(&kernel, "flag", YES));
	assert(writes == before);
	task->signal = MP_TASK_SIG_DEAD;
}

int main(void) {
	mp_process_t app = { 0 };
	mp_process_spec_t spec = { .name = "reader", .domain = &kernel.systemDomain, .rights = 0 };
	mp_bool_t value;

	mp_task_init(&kernel, &kernel.tasks);
	mp_process_boot(&kernel);
	assert(mp_kflash_init(&kernel));
	assert(!mp_kflash_set_bool(&kernel, "flag", NO));
	assert(mp_task_create(&kernel.tasks, "writer", writer, NULL, 0));
	mp_task_tick(&kernel.tasks);
	assert(mp_process_init(&kernel, &app, &spec));
	assert(mp_task_create_in(&kernel.tasks, &app, "reader", reader, NULL, 0));
	mp_task_tick(&kernel.tasks);
	assert(mp_kflash_get(&kernel, "flag", &value, sizeof(value)) && value == YES);
	assert(mp_process_fini(&app));
	mp_process_shutdown(&kernel);
	return(0);
}
