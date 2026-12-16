export const phi = {
	kind: "module",
	name: "PHY",
	label: "PHY",
	group: ["network"],
	description: "One physical medium, listed at boot and left off the device registry. RADIO tunes a carrier. ETHERNET sets a link speed. A protocol or a series driver acquires the medium for one owner, then talks to a MAC. Not a device class.",
	define: "SUPPORT_COMMON_PHY",
	sources: ["phy.c"],
	headers: ["phy.h"],
	tests: ["test/phy.c"],
}
