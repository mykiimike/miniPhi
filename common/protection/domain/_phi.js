export const phi = {
	kind: "module",
	name: "DOMAIN",
	label: "Domain",
	group: ["protection"],
	description: "A protection domain: a name, a maximum rights mask, and a refcount of attached processes. The caller owns the struct. Destruction waits until every process has detached. With MEM and PROCESS, teardown releases allocations owned by the domain.",
	define: "SUPPORT_COMMON_DOMAIN",
	sources: ["domain.c"],
	headers: ["domain.h"],
	tests: ["test/domain.c"],
}
