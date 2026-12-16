export const phi = {
	kind: "module",
	name: "FRAME",
	label: "Frame MAC",
	group: ["network"],
	description: "One MAC instance bound to one PHY: station address, up, down, receive arm, transmit, receive, recycle. The series fills the face, including the PHY pointer, and keeps the instance. A protocol holds that instance, takes the PHY hold, tunes, then talks to the MAC. mp_net_frame_valid() checks the PHY and every mandatory callback. Not a device class.",
	define: "SUPPORT_COMMON_FRAME",
	sources: ["frame.c"],
	headers: ["frame.h"],
	requires: ["PHY"],
	tests: ["test/frame.c"],
}
