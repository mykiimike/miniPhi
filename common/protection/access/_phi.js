export const phi = {
	kind: "module",
	name: "ACCESS",
	label: "Access",
	group: ["protection"],
	description: "Effective rights of a domain, an optional user, and a process mask. A missing or closed domain denies. No user is a service: the domain and the mask decide alone. A disabled user denies.",
	define: "SUPPORT_COMMON_ACCESS",
	sources: ["access.c"],
	headers: ["access.h"],
	requires: ["DOMAIN"],
	tests: ["test/access.c", "test/nouser.c"],
}
