/* SCA inventory of the modules under common/crypto.
 *
 * Each of those modules declares sca: { status, note } in its _phi.js.
 * status is masked, blinded, hedged, partial, none or todo. A note is
 * required except for todo. masked, blinded, hedged and partial must
 * mention MP_CRYPTO_SCA in their sources and require MASK. masked and
 * partial must list a non-empty tvla array.
 *
 * node config/scalint.js            errors fail; todo is a warning
 * node config/scalint.js --strict   todo fails too
 * node config/scalint.js --doc      rewrite the table in docs/crypto/THREAT-MODEL.md
 */

import fs from "node:fs"
import path from "node:path"
import { fileURLToPath } from "node:url"
import { loadCatalog } from "./catalog.js"

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..")
const doc = path.join(root, "docs", "crypto", "THREAT-MODEL.md")
const begin = "<!-- sca:begin -->"
const end = "<!-- sca:end -->"
const statuses = ["masked", "blinded", "hedged", "partial", "none", "todo"]
const needsMask = new Set(["masked", "blinded", "hedged", "partial"])
const needsTvla = new Set(["masked", "partial"])

const args = process.argv.slice(2)
let strict = false
let writeDoc = false
for (const arg of args) {
	if (arg === "--strict")
		strict = true
	else if (arg === "--doc")
		writeDoc = true
	else {
		console.error("unknown argument: " + arg)
		process.exit(1)
	}
}

function underCrypto(dir) {
	return dir === "common/crypto" || dir.startsWith("common/crypto/")
}

function cell(text) {
	return String(text).replace(/\|/g, "\\|").replace(/\s+/g, " ").trim()
}

function mentions(record) {
	const sources = record.data.sources || []
	let hit = false
	for (const rel of sources) {
		const file = path.join(root, rel)
		if (!fs.existsSync(file))
			return rel + " is missing"
		if (fs.readFileSync(file, "utf8").includes("MP_CRYPTO_SCA"))
			hit = true
	}
	if (!hit)
		return "sources do not mention MP_CRYPTO_SCA"
	return null
}

const catalog = await loadCatalog(root)
const broken = (catalog.problems || []).filter((problem) => problem.level === "error")
if (broken.length) {
	for (const problem of broken)
		console.error(problem.text)
	console.error(broken.length + " catalog error" + (broken.length === 1 ? "" : "s"))
	process.exit(1)
}

const modules = catalog.modules
	.filter((record) => underCrypto(record.dir))
	.sort((a, b) => a.dir.localeCompare(b.dir) || a.name.localeCompare(b.name))

const count = {}
for (const status of statuses)
	count[status] = 0

const rows = []
let errors = 0
let todos = 0

for (const record of modules) {
	const sca = record.data.sca
	if (!sca || typeof sca !== "object" || Array.isArray(sca)) {
		console.error(record.name + ": no sca field")
		errors++
		continue
	}
	if (!statuses.includes(sca.status)) {
		console.error(record.name + ": sca.status must be " + statuses.join(", "))
		errors++
		continue
	}
	if (typeof sca.note !== "string") {
		console.error(record.name + ": sca.note must be a string")
		errors++
	}
	else if (sca.status !== "todo" && sca.note.trim() === "") {
		console.error(record.name + ": sca.note is empty")
		errors++
	}
	count[sca.status]++
	const note = typeof sca.note === "string" ? sca.note : ""
	rows.push("| " + cell(record.name) + " | " + sca.status + " | " + cell(note) + " |")
	if (sca.status === "todo") {
		console.log("warning: " + record.name + " is todo" + (note.trim() ? ": " + note.trim() : ""))
		todos++
	}
	if (needsMask.has(sca.status)) {
		const why = mentions(record)
		if (why) {
			console.error(record.name + ": " + why)
			errors++
		}
		const req = record.data.requires || []
		if (!req.includes("CRYPTO_MASK")) {
			console.error(record.name + ": status " + sca.status + " requires MASK")
			errors++
		}
	}
	if (needsTvla.has(sca.status)) {
		const tvla = record.data.tvla
		if (!Array.isArray(tvla) || !tvla.some((item) => typeof item === "string" && item !== "")) {
			console.error(record.name + ": status " + sca.status + " needs a non-empty tvla array")
			errors++
		}
	}
}

if (writeDoc) {
	if (!fs.existsSync(doc)) {
		console.error(doc + " is missing")
		errors++
	}
	else {
		const text = fs.readFileSync(doc, "utf8")
		const i = text.indexOf(begin)
		const j = text.indexOf(end)
		if (i < 0 || j < i) {
			console.error("THREAT-MODEL.md has no sca markers")
			errors++
		}
		else {
			const table = [
				"| Module | Status | Note |",
				"|---|---|---|",
				...rows,
			].join("\n")
			const next = text.slice(0, i + begin.length) + "\n" + table + "\n" + text.slice(j)
			if (next !== text)
				fs.writeFileSync(doc, next)
		}
	}
}

const summary = statuses.map((status) => status + " " + count[status]).join(", ")
console.log("sca summary: " + summary)
if (errors)
	console.error(errors + " scalint error" + (errors === 1 ? "" : "s"))
if (strict && todos)
	console.error(todos + " todo module" + (todos === 1 ? "" : "s"))
if (errors || (strict && todos))
	process.exit(1)
