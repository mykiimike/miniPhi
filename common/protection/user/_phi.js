export const phi = {
	kind: "module",
	name: "USER",
	label: "User",
	group: ["protection"],
	description: "An optional identity: an immutable name and rights mask. Disable revokes the identity. The caller owns the struct.",
	define: "SUPPORT_COMMON_USER",
	sources: ["user.c"],
	headers: ["user.h"],
	tests: ["test/user.c", "test/held.c"],
}
