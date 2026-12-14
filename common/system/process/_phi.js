export const phi = {
	kind: "module",
	name: "PROCESS",
	label: "Processes",
	group: ["system"],
	description: "Group tasks under a caller-owned process. Tasks inherit their creator's process. With MEM, a chunk can belong to a task, a process or a domain. No separate heap or stack is required.",
	define: "SUPPORT_COMMON_PROCESS",
	requires: ["TASK"],
	sources: ["process.c", "memory.c"],
	headers: ["process.h"],
	tests: ["test/process.c", "test/memory.c"],
}
