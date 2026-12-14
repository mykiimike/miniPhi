export const phi = {
	kind: "module",
	name: "SESSION",
	label: "Sessions",
	group: ["protection"],
	description: "A process for one peer, with a transport label, an optional remote address and cooperative revocation. With USER, the caller supplies the verified identity. Without USER, a session is a service. A NULL user is never an anonymous login.",
	define: "SUPPORT_COMMON_SESSION",
	requires: ["PROCESS", "ACCESS"],
	sources: ["session.c"],
	headers: ["session.h"],
	tests: ["test/lifetime.c", "test/nouser.c"],
}
