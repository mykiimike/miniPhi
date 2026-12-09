/* Host test of structured command replies. Not linked into the firmware. */

#include <stdio.h>
#include <string.h>

#define SUPPORT_COMMON_COMMANDER
#define MP_COMMANDER_MAX 8
#include "../commander.c"

static int failed;
static int ran;

static void expect(int cond, const char *msg) {
	if(cond)
		return;
	failed++;
	fprintf(stderr, "fail: %s\n", msg);
}

static int same(const char *got, const char *want) {
	if(!got || !want)
		return(0);
	return(strcmp(got, want) == 0);
}

static const char *cell(const mp_command_reply_t *reply, int index) {
	return(mp_command_reply_string(reply, mp_command_reply_field(reply, index)));
}

struct slot_want {
	const char *name;
	const char *kind;
	int option;
	int required;
	const char *unit;
	const char *help;
};

static const char *const probeModes[] = { "auto", "manual", NULL };

static const mp_command_param_t probeParams[] = {
	{ "gain", "Gain", NULL, MP_COMMAND_ARG_INT, 0, 10, NULL, "dB", NO },
	{ "level", "Level", "probe level", MP_COMMAND_ARG_FLOAT, 0, 0, NULL, "V", NO },
	{ "note", "Note", NULL, MP_COMMAND_ARG_STRING, 0, 0, NULL, NULL, YES },
	{ NULL }
};
static const mp_command_param_t probeOptions[] = {
	{ "loud", "Loud", "louder", MP_COMMAND_ARG_BOOL, 0, 0, NULL, NULL, YES },
	{ "force", "Force", NULL, MP_COMMAND_ARG_NONE, 0, 0, NULL, NULL, YES },
	{ "mode", "Mode", NULL, MP_COMMAND_ARG_SELECT, 0, 0, probeModes, NULL, YES },
	{ NULL }
};

static const struct slot_want probeRows[] = {
	{ "gain", "int", 0, 1, "dB", "" },
	{ "level", "float", 0, 1, "V", "probe level" },
	{ "note", "string", 0, 0, "", "" },
	{ "loud", "bool", 1, 0, "", "louder" },
	{ "force", "flag", 1, 0, "", "" },
	{ "mode", "select", 1, 0, "", "" },
};

static const struct slot_want helpRow = {
	"command", "string", 0, 0, "", "a command to describe"
};

static void expect_value(const mp_command_reply_t *reply, int index, const char *want, const char *msg) {
	char buf[32];
	int n;

	n = mp_command_reply_value_text(reply, mp_command_reply_field(reply, index), buf, (int)sizeof(buf));
	expect(n == (int)strlen(want), msg);
	expect(strcmp(buf, want) == 0, msg);
}

static void expect_slot(const mp_command_reply_t *reply, int row, const struct slot_want *want) {
	int base;
	const mp_command_field_t *field;
	char buf[8];
	char msg[64];

	base = row * 6;
	snprintf(msg, sizeof(msg), "%s name", want->name);
	expect(same(cell(reply, base), want->name), msg);
	snprintf(msg, sizeof(msg), "%s kind", want->name);
	expect(same(cell(reply, base + 1), want->kind), msg);
	field = mp_command_reply_field(reply, base + 2);
	snprintf(msg, sizeof(msg), "%s option", want->name);
	expect(field && field->arg == MP_COMMAND_ARG_BOOL && field->as.on == want->option, msg);
	expect(mp_command_reply_value_text(reply, field, buf, (int)sizeof(buf)) == 1, msg);
	expect(buf[0] == (want->option ? '1' : '0') && buf[1] == 0, msg);
	field = mp_command_reply_field(reply, base + 3);
	snprintf(msg, sizeof(msg), "%s required", want->name);
	expect(field && field->arg == MP_COMMAND_ARG_BOOL && field->as.on == want->required, msg);
	snprintf(msg, sizeof(msg), "%s unit", want->name);
	expect(same(cell(reply, base + 4), want->unit), msg);
	snprintf(msg, sizeof(msg), "%s help", want->name);
	expect(same(cell(reply, base + 5), want->help), msg);
	field = mp_command_reply_field(reply, base);
	snprintf(msg, sizeof(msg), "%s row", want->name);
	expect(field && field->row == (unsigned char)row, msg);
}

static void expect_list(const mp_command_reply_t *reply, int row, const char *name, const char *module, const char *label) {
	int base;
	const mp_command_field_t *field;
	char msg[32];

	base = row * 3;
	snprintf(msg, sizeof(msg), "list %s", name);
	field = mp_command_reply_field(reply, base);
	expect(field && field->row == (unsigned char)row, msg);
	expect(field && strcmp(field->name, "name") == 0, msg);
	expect(same(cell(reply, base), name), msg);
	expect(same(cell(reply, base + 1), module), msg);
	field = mp_command_reply_field(reply, base + 1);
	expect(field && strcmp(field->name, "module") == 0, msg);
	field = mp_command_reply_field(reply, base + 2);
	expect(field && strcmp(field->name, "label") == 0, msg);
	expect(same(cell(reply, base + 2), label), msg);
}

static mp_ret_t _ok(mp_kernel_t *kernel, mp_command_ctx_t *ctx,
	const mp_command_value_t *params, int paramCount,
	const mp_command_value_t *options, int optionCount,
	mp_command_reply_t *reply, void *user) {
	(void)kernel;
	(void)ctx;
	(void)params;
	(void)paramCount;
	(void)options;
	(void)optionCount;
	(void)reply;
	(void)user;
	return(TRUE);
}

static mp_ret_t _touch(mp_kernel_t *kernel, mp_command_ctx_t *ctx,
	const mp_command_value_t *params, int paramCount,
	const mp_command_value_t *options, int optionCount,
	mp_command_reply_t *reply, void *user) {
	(void)kernel;
	(void)ctx;
	(void)params;
	(void)paramCount;
	(void)options;
	(void)optionCount;
	(void)reply;
	(void)user;
	ran++;
	return(TRUE);
}

static mp_ret_t _refuse(mp_kernel_t *kernel, mp_command_ctx_t *ctx,
	const mp_command_value_t *params, int paramCount,
	const mp_command_value_t *options, int optionCount,
	mp_command_reply_t *reply, void *user) {
	(void)kernel;
	(void)ctx;
	(void)params;
	(void)paramCount;
	(void)options;
	(void)optionCount;
	(void)reply;
	(void)user;
	return(FALSE);
}

static mp_ret_t _broke(mp_kernel_t *kernel, mp_command_ctx_t *ctx,
	const mp_command_value_t *params, int paramCount,
	const mp_command_value_t *options, int optionCount,
	mp_command_reply_t *reply, void *user) {
	(void)kernel;
	(void)ctx;
	(void)params;
	(void)paramCount;
	(void)options;
	(void)optionCount;
	(void)user;
	mp_command_reply_fail(reply, "no fix yet");
	return(TRUE);
}

static mp_ret_t _stop(mp_kernel_t *kernel, mp_command_ctx_t *ctx,
	const mp_command_value_t *params, int paramCount,
	const mp_command_value_t *options, int optionCount,
	mp_command_reply_t *reply, void *user) {
	(void)kernel;
	(void)ctx;
	(void)params;
	(void)paramCount;
	(void)options;
	(void)optionCount;
	(void)user;
	return(mp_command_reply_fail(reply, "stopped"));
}

int main(void) {
	mp_kernel_t kernel;
	mp_command_ctx_t ctx;
	mp_command_t alpha, beta, probe, touch, refuse, broke, stop;
	mp_command_field_t fields[48];
	char text[512];
	mp_command_reply_t reply;
	const char *argv[2];
	const mp_command_field_t *field;
	char scratch[4];
	int i;
	int rows;

	scratch[0] = 'q';
	mp_command_reply_init(NULL, NULL, 1, scratch, 4);
	expect(mp_command_reply_bool(NULL, "on", NULL, 1) == FALSE, "null bool");
	expect(mp_command_reply_int(NULL, "n", NULL, 1) == FALSE, "null int");
	expect(mp_command_reply_float(NULL, "n", NULL, 1.0f) == FALSE, "null float");
	expect(mp_command_reply_text(NULL, "n", NULL, "a") == FALSE, "null text");
	expect(mp_command_reply_row(NULL) == FALSE, "null row");
	expect(mp_command_reply_fail(NULL, "a") == FALSE, "null fail");
	expect(mp_command_reply_count(NULL) == 0, "null count");
	expect(mp_command_reply_rows(NULL) == 0, "null rows");
	expect(mp_command_reply_field(NULL, 0) == NULL, "null field");
	expect(mp_command_reply_string(NULL, NULL) == NULL, "null string");
	expect(mp_command_reply_value_text(NULL, NULL, scratch, 4) == 0, "null value");
	expect(scratch[0] == 0, "null value clears");

	{
		const char *gainName = "gain";
		const char *gainUnit = "dB";
		const char *noteUnit = "text";
		char word[8];
		char small[8];
		int n;

		mp_command_reply_init(&reply, fields, 48, text, (int)sizeof(text));
		expect(mp_command_reply_count(&reply) == 0, "empty count");
		expect(mp_command_reply_rows(&reply) == 0, "empty rows");
		expect(mp_command_reply_row(&reply) == FALSE, "empty row");
		expect(reply.truncated == NO && reply.row == 0, "empty row stays");
		expect(mp_command_reply_int(&reply, NULL, NULL, 1) == FALSE, "null name");
		expect(mp_command_reply_int(&reply, "bad name", NULL, 1) == FALSE, "bad name");
		expect(reply.truncated == NO && mp_command_reply_count(&reply) == 0, "bad name stores nothing");

		expect(mp_command_reply_bool(&reply, "enabled", "flag", 1) == TRUE, "bool with unit");
		expect(mp_command_reply_bool(&reply, "muted", NULL, 0) == TRUE, "bool without unit");
		expect(mp_command_reply_int(&reply, gainName, gainUnit, 42) == TRUE, "int with unit");
		expect(mp_command_reply_int(&reply, "loss", NULL, -123456L) == TRUE, "int without unit");
		expect(mp_command_reply_float(&reply, "volts", "V", 1.5f) == TRUE, "float with unit");
		expect(mp_command_reply_float(&reply, "ratio", NULL, -0.5f) == TRUE, "float without unit");
		strcpy(word, "board");
		expect(mp_command_reply_text(&reply, "note", noteUnit, word) == TRUE, "string with unit");
		strcpy(word, "gone");
		expect(mp_command_reply_text(&reply, "tag", NULL, "ab") == TRUE, "string without unit");
		expect(mp_command_reply_text(&reply, "empty", NULL, NULL) == TRUE, "null string value");
		expect(mp_command_reply_count(&reply) == 9, "nine fields");
		expect(mp_command_reply_rows(&reply) == 1, "one object");
		expect(mp_command_reply_field(&reply, 9) == NULL, "past the end");
		expect(mp_command_reply_string(&reply, mp_command_reply_field(&reply, 2)) == NULL, "int is not text");

		field = mp_command_reply_field(&reply, 0);
		expect(field && field->arg == MP_COMMAND_ARG_BOOL && field->as.on == 1, "bool on");
		expect(field->unit && strcmp(field->unit, "flag") == 0, "bool unit");
		expect(field->row == 0, "bool row");
		field = mp_command_reply_field(&reply, 1);
		expect(field && field->arg == MP_COMMAND_ARG_BOOL && field->as.on == 0 && field->unit == NULL, "bool off");
		field = mp_command_reply_field(&reply, 2);
		expect(field && field->name == gainName && field->unit == gainUnit, "int name and unit");
		expect(field->arg == MP_COMMAND_ARG_INT && field->as.integer == 42, "int value");
		field = mp_command_reply_field(&reply, 3);
		expect(field && field->unit == NULL && field->as.integer == -123456L, "negative int");
		field = mp_command_reply_field(&reply, 4);
		expect(field && field->arg == MP_COMMAND_ARG_FLOAT && field->as.number == 1.5f, "float value");
		expect(field->unit && strcmp(field->unit, "V") == 0, "float unit");
		field = mp_command_reply_field(&reply, 5);
		expect(field && field->unit == NULL && field->as.number == -0.5f, "float without unit value");
		field = mp_command_reply_field(&reply, 6);
		expect(field && field->unit == noteUnit, "string unit");
		expect(same(mp_command_reply_string(&reply, field), "board"), "string was copied");
		field = mp_command_reply_field(&reply, 7);
		expect(field && field->unit == NULL && same(mp_command_reply_string(&reply, field), "ab"), "short string");
		expect(same(cell(&reply, 8), ""), "null string is empty");

		expect_value(&reply, 0, "1", "bool text on");
		expect_value(&reply, 1, "0", "bool text off");
		expect_value(&reply, 2, "42", "int text");
		expect_value(&reply, 3, "-123456", "negative int text");
		expect_value(&reply, 4, "1.5", "float text");
		expect_value(&reply, 5, "-0.5", "negative float text");
		expect_value(&reply, 6, "board", "string text");
		expect_value(&reply, 8, "", "empty string text");
		memset(small, 'x', sizeof(small));
		n = mp_command_reply_value_text(&reply, mp_command_reply_field(&reply, 3), small, 4);
		expect(n == 7, "short length");
		expect(small[0] == '-' && small[1] == '1' && small[2] == '2' && small[3] == 0, "short text");
		expect(small[4] == 'x', "short does not overrun");
		expect(mp_command_reply_value_text(&reply, mp_command_reply_field(&reply, 2), NULL, 0) == 2, "null destination");
	}

	{
		const char *gainUnit = "dB";
		int len;

		mp_command_reply_init(&reply, fields, 8, text, (int)sizeof(text));
		expect(mp_command_reply_text(&reply, "name", NULL, "left") == TRUE, "row name");
		expect(mp_command_reply_int(&reply, "gain", gainUnit, 1) == TRUE, "row gain");
		expect(mp_command_reply_rows(&reply) == 1, "row 0 counts");
		expect(mp_command_reply_row(&reply) == TRUE, "open row");
		expect(reply.row == 1 && mp_command_reply_rows(&reply) == 1, "empty row is not counted");
		expect(mp_command_reply_text(&reply, "Name", NULL, "right") == TRUE, "matching name");
		expect(mp_command_reply_int(&reply, "GAIN", NULL, 2) == TRUE, "matching gain");
		expect(mp_command_reply_count(&reply) == 4, "two rows");
		expect(mp_command_reply_rows(&reply) == 2, "row count");
		expect(reply.truncated == NO, "rows fit");
		field = mp_command_reply_field(&reply, 0);
		expect(field && field->row == 0 && field->arg == MP_COMMAND_ARG_STRING, "first name");
		expect(same(mp_command_reply_string(&reply, field), "left"), "left");
		field = mp_command_reply_field(&reply, 1);
		expect(field && field->row == 0 && field->unit == gainUnit && field->as.integer == 1, "first gain");
		field = mp_command_reply_field(&reply, 2);
		expect(field && field->row == 1 && same(mp_command_reply_string(&reply, field), "right"), "second name");
		field = mp_command_reply_field(&reply, 3);
		expect(field && field->row == 1 && field->arg == MP_COMMAND_ARG_INT && field->unit == NULL, "second gain");
		expect(field->as.integer == 2, "second gain value");

		mp_command_reply_init(&reply, fields, 8, text, (int)sizeof(text));
		expect(mp_command_reply_text(&reply, "name", NULL, "a") == TRUE, "schema name");
		expect(mp_command_reply_int(&reply, "gain", NULL, 1) == TRUE, "schema gain");
		expect(mp_command_reply_row(&reply) == TRUE, "schema row");
		len = reply.textLen;
		expect(mp_command_reply_text(&reply, "title", NULL, "zz") == FALSE, "mismatched name");
		expect(mp_command_reply_count(&reply) == 2 && reply.textLen == len, "mismatch stores nothing");
		expect(reply.truncated == NO && reply.row == 1, "mismatch is not truncated");
		expect(mp_command_reply_int(&reply, "name", NULL, 4) == FALSE, "mismatched type");
		expect(mp_command_reply_count(&reply) == 2 && reply.truncated == NO, "type stores nothing");
		expect(mp_command_reply_text(&reply, "name", NULL, "b") == TRUE, "short name");
		expect(mp_command_reply_row(&reply) == FALSE, "short row");
		expect(reply.row == 1 && reply.truncated == NO && mp_command_reply_count(&reply) == 3, "short row stays");

		mp_command_reply_init(&reply, fields, 8, text, (int)sizeof(text));
		expect(mp_command_reply_int(&reply, "gain", NULL, 1) == TRUE, "dup first");
		expect(mp_command_reply_int(&reply, "loss", NULL, 2) == TRUE, "dup second");
		expect(mp_command_reply_int(&reply, "GAIN", NULL, 3) == FALSE, "duplicate name");
		expect(mp_command_reply_count(&reply) == 2 && reply.truncated == NO, "duplicate stores nothing");
		expect(mp_command_reply_field(&reply, 0)->as.integer == 1, "duplicate left the first");

		mp_command_reply_init(&reply, fields, 1, text, (int)sizeof(text));
		expect(mp_command_reply_int(&reply, "gain", NULL, 1) == TRUE, "full first");
		expect(mp_command_reply_int(&reply, "GAIN", NULL, 2) == FALSE, "duplicate while full");
		expect(reply.truncated == NO && mp_command_reply_count(&reply) == 1, "duplicate does not truncate");
		expect(mp_command_reply_field(&reply, 0)->as.integer == 1, "full duplicate keeps the value");

		mp_command_reply_init(&reply, fields, 2, text, (int)sizeof(text));
		expect(mp_command_reply_int(&reply, "left", NULL, 1) == TRUE, "cap left");
		expect(mp_command_reply_int(&reply, "right", NULL, 2) == TRUE, "cap right");
		expect(mp_command_reply_int(&reply, "more", NULL, 3) == FALSE, "field cap");
		expect(reply.truncated == YES && reply.error == NULL, "field cap truncates");
		expect(mp_command_reply_count(&reply) == 2, "earlier fields stay");
		expect(mp_command_reply_field(&reply, 0)->as.integer == 1, "left intact");
		expect(mp_command_reply_field(&reply, 1)->as.integer == 2, "right intact");
		expect(strcmp(mp_command_reply_field(&reply, 0)->name, "left") == 0, "left name");

		mp_command_reply_init(&reply, fields, 2, text, (int)sizeof(text));
		expect(mp_command_reply_int(&reply, "left", NULL, 1) == TRUE, "full row left");
		expect(mp_command_reply_int(&reply, "right", NULL, 2) == TRUE, "full row right");
		expect(mp_command_reply_row(&reply) == FALSE, "full row does not open");
		expect(reply.truncated == YES && reply.row == 0, "full row truncates");
		expect(mp_command_reply_count(&reply) == 2, "full row keeps both");
	}

	{
		mp_command_field_t few[4];
		char pool[4];

		mp_command_reply_init(&reply, few, 4, pool, (int)sizeof(pool));
		expect(mp_command_reply_text(&reply, "name", NULL, "hello") == FALSE, "text does not fit");
		expect(reply.truncated == YES && mp_command_reply_count(&reply) == 0, "text cap stores nothing");

		mp_command_reply_init(&reply, few, 4, pool, (int)sizeof(pool));
		expect(mp_command_reply_text(&reply, "name", NULL, "abc") == TRUE, "text fills the pool");
		expect(mp_command_reply_text(&reply, "more", NULL, "") == FALSE, "no room for another text");
		expect(reply.truncated == YES && mp_command_reply_count(&reply) == 1, "earlier text stays");
		expect(same(mp_command_reply_string(&reply, mp_command_reply_field(&reply, 0)), "abc"), "abc intact");
	}

	{
		mp_command_field_t few[4];
		char pool[64];
		char word[8];
		char reason[32];

		mp_command_reply_init(&reply, few, 4, pool, (int)sizeof(pool));
		strcpy(word, "keep");
		expect(mp_command_reply_text(&reply, "name", NULL, word) == TRUE, "field before fail");
		strcpy(word, "xxxx");
		strcpy(reason, "no fix yet");
		expect(mp_command_reply_fail(&reply, reason) == FALSE, "fail");
		strcpy(reason, "gone");
		expect(same(reply.error, "no fix yet"), "reason was copied");
		expect(mp_command_reply_count(&reply) == 1, "fail keeps fields");
		expect(same(mp_command_reply_string(&reply, mp_command_reply_field(&reply, 0)), "keep"), "fail keeps text");
		expect(reply.truncated == NO, "a copied reason fits");

		mp_command_reply_init(&reply, few, 4, pool, 8);
		expect(mp_command_reply_fail(&reply, "abcdefghij") == FALSE, "cut fail");
		expect(same(reply.error, "abcdefg"), "reason was cut");
		expect(reply.truncated == NO, "a cut reason is not truncated");

		mp_command_reply_init(&reply, few, 4, pool, 4);
		expect(mp_command_reply_text(&reply, "name", NULL, "abc") == TRUE, "pool filled");
		expect(mp_command_reply_fail(&reply, "reason") == FALSE, "fail on a full pool");
		expect(reply.truncated == YES && same(reply.error, "truncated"), "no room");
		expect(mp_command_reply_count(&reply) == 1, "full fail keeps the field");
		expect(same(cell(&reply, 0), "abc"), "full fail keeps the text");

		mp_command_reply_init(&reply, few, 4, NULL, 0);
		expect(mp_command_reply_int(&reply, "gain", NULL, 5) == TRUE, "int needs no pool");
		expect(mp_command_reply_fail(&reply, "x") == FALSE, "fail without a pool");
		expect(reply.truncated == YES && same(reply.error, "truncated"), "missing pool");
		expect(mp_command_reply_field(&reply, 0)->as.integer == 5, "missing pool keeps the field");
	}

	memset(&kernel, 0, sizeof(kernel));
	memset(&alpha, 0, sizeof(alpha));
	memset(&beta, 0, sizeof(beta));
	memset(&probe, 0, sizeof(probe));
	memset(&touch, 0, sizeof(touch));
	memset(&refuse, 0, sizeof(refuse));
	memset(&broke, 0, sizeof(broke));
	memset(&stop, 0, sizeof(stop));
	memset(&ctx, 0, sizeof(ctx));
	mp_commander_init(&kernel);
	mp_command_reply_init(&reply, fields, 48, text, (int)sizeof(text));
	expect(mp_command_register(&kernel, &alpha, "SENSOR", "alpha", "Alpha", NULL, NULL, NULL, _ok, NULL) == TRUE, "register alpha");
	expect(mp_command_register(&kernel, &beta, NULL, "beta", NULL, NULL, NULL, NULL, _ok, NULL) == TRUE, "register beta");

	expect(mp_command_call(&kernel, &ctx, "help", 0, NULL, &reply) == TRUE, "help");
	expect(reply.ok == YES && reply.error == NULL && reply.truncated == NO, "help ok");
	expect(mp_command_reply_rows(&reply) == 3, "help rows");
	expect(mp_command_reply_count(&reply) == 9, "help fields");
	expect_list(&reply, 0, "help", "CORE", "Commands and their arguments");
	expect_list(&reply, 1, "alpha", "SENSOR", "Alpha");
	expect_list(&reply, 2, "beta", "", "");

	argv[0] = "help";
	expect(mp_command_call(&kernel, &ctx, "help", 1, argv, &reply) == TRUE, "help help");
	expect(reply.ok == YES && reply.error == NULL, "help help ok");
	expect(mp_command_reply_count(&reply) == 6 && mp_command_reply_rows(&reply) == 1, "help help one row");
	expect_slot(&reply, 0, &helpRow);

	argv[0] = "nope";
	expect(mp_command_call(&kernel, &ctx, "help", 1, argv, &reply) == FALSE, "help nope");
	expect(reply.ok == NO && same(reply.error, "unknown"), "help unknown");

	argv[0] = "alpha";
	expect(mp_command_call(&kernel, &ctx, "help", 1, argv, &reply) == TRUE, "help alpha");
	expect(reply.ok == YES && reply.error == NULL && mp_command_reply_count(&reply) == 0, "help alpha is empty");

	{
		mp_command_field_t few[8];
		char pool[64];
		mp_command_reply_t small;

		mp_command_reply_init(&small, few, 3, pool, (int)sizeof(pool));
		expect(mp_command_call(&kernel, &ctx, "help", 0, NULL, &small) == TRUE, "help stops when full");
		expect(small.ok == YES && small.error == NULL && small.truncated == YES, "full help is not a failure");
		expect(mp_command_reply_count(&small) == 3 && mp_command_reply_rows(&small) == 1, "one help row fit");
		expect(small.row == 0, "full help did not open a row");
		expect(same(cell(&small, 0), "help") && same(cell(&small, 1), "CORE"), "the row that fit");
		expect(same(cell(&small, 2), "Commands and their arguments"), "full label fit");

		mp_command_reply_init(&small, few, 8, pool, 10);
		expect(mp_command_call(&kernel, &ctx, "help", 0, NULL, &small) == TRUE, "help stops when text is full");
		expect(small.ok == YES && small.error == NULL && small.truncated == YES, "short text is not a failure");
		expect(mp_command_reply_count(&small) == 2, "name and module fit");
		expect(same(cell(&small, 0), "help") && same(cell(&small, 1), "CORE"), "text that fit");
	}

	expect(mp_command_register(&kernel, &probe, "SENSOR", "probe", "Probe", NULL, probeParams, probeOptions, _ok, NULL) == TRUE, "register probe");
	argv[0] = "probe";
	mp_command_reply_init(&reply, fields, 48, text, (int)sizeof(text));
	expect(mp_command_call(&kernel, &ctx, "help", 1, argv, &reply) == TRUE, "help probe");
	expect(reply.ok == YES && reply.error == NULL, "help probe ok");
	rows = (int)(sizeof(probeRows) / sizeof(probeRows[0]));
	expect(mp_command_reply_count(&reply) == rows * 6, "probe fields");
	expect(mp_command_reply_rows(&reply) == rows, "probe rows");
	for(i = 0; i < rows; i++)
		expect_slot(&reply, i, &probeRows[i]);

	expect(mp_command_register(&kernel, &touch, "CORE", "touch", NULL, NULL, NULL, NULL, _touch, NULL) == TRUE, "register touch");
	expect(mp_command_register(&kernel, &refuse, "CORE", "refuse", NULL, NULL, NULL, NULL, _refuse, NULL) == TRUE, "register refuse");
	expect(mp_command_register(&kernel, &broke, "CORE", "broke", NULL, NULL, NULL, NULL, _broke, NULL) == TRUE, "register broke");
	expect(mp_command_register(&kernel, &stop, "CORE", "stop", NULL, NULL, NULL, NULL, _stop, NULL) == TRUE, "register stop");

	ran = 0;
	expect(mp_command_call(&kernel, &ctx, "touch", 0, NULL, &reply) == TRUE, "touch");
	expect(ran == 1 && reply.ok == YES && reply.error == NULL, "touch ran");
	expect(mp_command_call(&kernel, &ctx, "touch", 0, NULL, NULL) == FALSE, "null reply");
	expect(ran == 1, "null reply did not run");

	expect(mp_command_call(&kernel, &ctx, "refuse", 0, NULL, &reply) == FALSE, "refused");
	expect(reply.ok == NO && same(reply.error, "refused"), "refused text");

	expect(mp_command_call(&kernel, &ctx, "broke", 0, NULL, &reply) == FALSE, "fail then true");
	expect(reply.ok == NO && same(reply.error, "no fix yet"), "fail reason kept");

	expect(mp_command_call(&kernel, &ctx, "stop", 0, NULL, &reply) == FALSE, "fail then false");
	expect(reply.ok == NO && same(reply.error, "stopped"), "fail is not refused");

	mp_commander_fini(&kernel);
	expect(mp_command_count(&kernel) == 0, "fini clears help");
	expect(mp_command_call(&kernel, &ctx, "help", 0, NULL, &reply) == FALSE, "help gone");
	expect(same(reply.error, "unknown"), "help gone text");

	if(failed) {
		fprintf(stderr, "%d failed\n", failed);
		return(1);
	}
	printf("ok\n");
	return(0);
}
