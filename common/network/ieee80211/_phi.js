export const phi = {
	kind: "module",
	name: "IEEE80211",
	label: "IEEE 802.11",
	group: ["network"],
	description: "IEEE 802.11 management frames on a caller-owned station. Builds a beacon or a probe request, checks the FCS, reads the SSID. start() acquires the frame PHY, tunes an exact 2.4 GHz channel at 20 MHz, and brings that MAC up. Scan across channels, association and WPA are later.",
	define: "SUPPORT_COMMON_IEEE80211",
	sources: ["ieee80211.c"],
	headers: ["ieee80211.h"],
	requires: ["FRAME", "PHY"],
	tests: ["test/parse.c", "test/lifecycle.c"],
}
