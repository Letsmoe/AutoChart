// Validates a generated level folder: Info.dat against the community v2 info schema and that of the bsmap library,
// every difficulty against the library's v3 schema.
// Usage: deno run -c tests/deno.json -A tests/validate_level.ts <folder>
import { Ajv } from "ajv";
import * as v from "valibot";
import { InfoSchema } from "../.tools/third_party/jsmap/src/beatmap/schema/v2/declaration/mod.ts";
import { DifficultySchema } from "../.tools/third_party/jsmap/src/beatmap/schema/v3/declaration/mod.ts";

const levelFolder = Deno.args[0];
const readJson = async (name: string) => JSON.parse(await Deno.readTextFile(`${levelFolder}/${name}`));
const failures: string[] = [];

const infoSchema = JSON.parse(
  await Deno.readTextFile(new URL("../.tools/third_party/beatmap-schemas/schemas/info.schema.json", import.meta.url)),
);
const validateInfo = new Ajv({ strict: false, allErrors: true, unicodeRegExp: false, validateFormats: false }).compile(
  infoSchema,
);
const info = await readJson("Info.dat");
const infoResult = v.safeParse(InfoSchema, info);
if (!infoResult.success) {
  failures.push(`Info.dat: ${infoResult.issues.map((issue) => `${v.getDotPath(issue)} ${issue.message}`).join("; ")}`);
}
// The community schema describes version 2.0.0 and refuses the fields that 2.1.0 added.
const newerFields = new Set(["_environmentNames", "_colorSchemes", "_beatmapColorSchemeIdx", "_environmentNameIdx"]);
const olderInfo = JSON.parse(JSON.stringify(info), (name, value) => {
  if (newerFields.has(name)) {
    return undefined;
  }
  return value;
});
if (!validateInfo(olderInfo)) {
  failures.push(`Info.dat: ${JSON.stringify(validateInfo.errors)}`);
}
for (const { useOverride, colorScheme } of info._colorSchemes) {
  const { colorSchemeId: _, ...colors } = colorScheme;
  const parts = Object.values(colors as Record<string, Fields>).flatMap((color) => Object.values(color));
  if (!useOverride || parts.some((part) => part < 0 || part > 1)) {
    failures.push(`Info.dat: unusable colour scheme ${JSON.stringify(colorScheme)}`);
  }
}

for (const file of [info._songFilename, info._coverImageFilename]) {
  await Deno.stat(`${levelFolder}/${file}`).catch(() => failures.push(`Info.dat: missing file ${file}`));
}

type Fields = Record<string, number>;

const isCell = (column: number, row: number) => column >= 0 && column <= 3 && row >= 0 && row <= 2;
const isInRange: Record<string, (entry: Fields) => boolean> = {
  colorNotes: (note) =>
    isCell(note.x, note.y) && (note.c === 0 || note.c === 1) && note.d >= 0 && note.d <= 8 && note.b >= 0,
  bombNotes: (bomb) => isCell(bomb.x, bomb.y) && bomb.b >= 0,
  obstacles: (wall) =>
    isCell(wall.x, wall.y) && wall.w >= 1 && wall.x + wall.w <= 4 && wall.h >= 1 && wall.h <= 5 && wall.d > 0,
  sliders: (arc) => isCell(arc.x, arc.y) && isCell(arc.tx, arc.ty) && arc.tb > arc.b,
  burstSliders: (chain) =>
    isCell(chain.x, chain.y) && isCell(chain.tx, chain.ty) && chain.tb >= chain.b && chain.sc >= 2,
  basicBeatmapEvents: (event) => event.b >= 0 && event.i >= 0,
};

for (const beatmapSet of info._difficultyBeatmapSets) {
  for (const beatmap of beatmapSet._difficultyBeatmaps) {
    const difficulty = await readJson(beatmap._beatmapFilename);
    const result = v.safeParse(DifficultySchema, difficulty);
    if (!result.success) {
      failures.push(
        `${beatmap._beatmapFilename}: ${result.issues
          .slice(0, 5)
          .map((issue) => issue.message)
          .join("; ")}`,
      );
    }
    for (const [kind, isValid] of Object.entries(isInRange)) {
      const misplaced = difficulty[kind].filter((entry: Fields) => !isValid(entry));
      failures.push(
        ...misplaced.map(
          (entry: Fields) => `${beatmap._beatmapFilename}: ${kind} out of range ${JSON.stringify(entry)}`,
        ),
      );
    }
    const counts = Object.keys(isInRange).map((kind) => `${difficulty[kind].length} ${kind}`);
    console.log(`${beatmap._beatmapFilename}: ${counts.join(", ")}`);
  }
}

if (failures.length > 0) {
  console.error(failures.join("\n"));
  Deno.exit(1);
}
console.log("level is valid");
