import { readFile } from "node:fs/promises";
import { resolve } from "node:path";
import {
  WIKIMEDIA_MAX_QIDS,
  WIKIMEDIA_MIN_INTERVAL_MS,
  WikimediaBackoffError,
  discoverMasterpieceQids,
  fetchMasterpieceWikimedia,
  verifyMasterpieceThumbnail,
} from "../src/gallery/masterpieces-wikimedia.ts";

type SeedFile = { version?: unknown; qids?: unknown; artistQids?: unknown };
const defaultSeeds = new URL("../data/masterpieces-seeds.json", import.meta.url);
const defaultOperatorSeeds = new URL("../data/masterpieces-operator-seeds.json", import.meta.url);

function argument(name: string): string | undefined {
  const index = process.argv.indexOf(name);
  return index >= 0 ? process.argv[index + 1] : undefined;
}

function validQid(value: unknown): value is string { return typeof value === "string" && /^Q[1-9]\d{0,11}$/u.test(value); }

async function loadSeeds(path: URL | string): Promise<{ qids: string[]; artistQids: string[] }> {
  const text = await readFile(path, "utf8");
  const parsed = JSON.parse(text) as SeedFile;
  const qids = Array.isArray(parsed.qids) ? parsed.qids.map((item) => {
    if (validQid(item)) return item;
    if (item && typeof item === "object" && validQid((item as { qid?: unknown }).qid)) return (item as { qid: string }).qid;
    return null;
  }) : null;
  if (parsed.version !== 1 || !qids || qids.some((item) => item === null) ||
      (parsed.artistQids !== undefined && (!Array.isArray(parsed.artistQids) || parsed.artistQids.some((item) => !validQid(item))))) {
    throw new Error(`Invalid operator seed file: ${String(path)}`);
  }
  return { qids: qids as string[], artistQids: (parsed.artistQids as string[] | undefined) ?? [] };
}

async function main() {
  if (!process.argv.includes("--live")) {
    process.stdout.write("Read-only Wikimedia probe. Run with --live to contact Wikidata, Commons, and Pageviews.\n");
    return;
  }
  const operatorPath = argument("--operator-file");
  const operatorSeeds = await loadSeeds(operatorPath ? resolve(operatorPath) : defaultOperatorSeeds);
  const fixedSeeds = await loadSeeds(defaultSeeds);
  if (fixedSeeds.qids.length !== 8) throw new Error("Expected eight checked-in seed QIDs");
  const qids = [...new Set([...fixedSeeds.qids, ...operatorSeeds.qids])];
  if (qids.length > WIKIMEDIA_MAX_QIDS) throw new Error(`At most ${WIKIMEDIA_MAX_QIDS} QIDs can be probed per run`);
  const candidates = await fetchMasterpieceWikimedia(qids);
  const creatorQids = [...new Set(candidates.flatMap((item) => item.creatorLabels.map((creator) => creator.qid)))];
  const discoveryArtists = [...new Set([...operatorSeeds.artistQids, ...creatorQids])];
  if (process.argv.includes("--discover") && discoveryArtists.length)
    await new Promise<void>((resolveWait) => setTimeout(resolveWait, WIKIMEDIA_MIN_INTERVAL_MS));
  const discovery = process.argv.includes("--discover")
    ? await discoverMasterpieceQids(discoveryArtists, { limit: Number(argument("--limit") ?? WIKIMEDIA_MAX_QIDS) })
    : [];
  const verifyThumbnails = process.argv.includes("--verify-thumbnails");
  const output = [];
  for (const item of candidates) {
    const thumbnail = verifyThumbnails && item.thumbnail
      ? await verifyMasterpieceThumbnail(item.thumbnail)
      : undefined;
    output.push({
      qid: item.qid,
      titleEn: item.titleEn,
      titleJa: item.titleJa,
      enwikiTitle: item.enwikiTitle,
      jawikiTitle: item.jawikiTitle,
      p18CurrentFile: item.p18CurrentFile,
      imageFile: item.imageFile,
      commonsPageId: item.commonsPageId,
      commonsRevisionId: item.commonsRevisionId,
      commonsRevisionTimestamp: item.commonsRevisionTimestamp,
      fileTimestamp: item.fileTimestamp,
      sha1: item.sha1,
      sourcePageUrl: item.sourcePageUrl,
      thumbnail: item.thumbnail,
      thumbnailCheck: thumbnail ?? (verifyThumbnails ? null : "not-requested"),
      rights: { classification: item.rights.classification, reviewed: item.rights.reviewed, reasons: item.rights.reasons,
        licenseShortName: item.rights.licenseShortName, licenseUrl: item.rights.licenseUrl,
        usageTerms: item.rights.usageTerms, copyrighted: item.rights.copyrighted,
        attributionRequired: item.rights.attributionRequired, revisionTemplates: item.rights.revisionTemplates },
      pageviews: item.pageviews,
      sitelinks: item.sitelinks,
      score: item.score,
      warnings: item.warnings,
    });
  }
  process.stdout.write(`${JSON.stringify({ mode: "read-only", qidCount: candidates.length, creatorQids,
    discoveryCount: discovery.length, discovery, candidates: output }, null, 2)}\n`);
}

main().catch((error: unknown) => {
  if (error instanceof WikimediaBackoffError) {
    process.stderr.write(`Wikimedia probe stopped: ${error.source} ${error.code}; status=${error.status}; retryAfter=${error.retryAfter}s\n`);
  } else {
    const message = error instanceof Error ? error.message : "Wikimedia probe failed";
    process.stderr.write(`Wikimedia probe stopped: ${message}\n`);
  }
  process.exitCode = 1;
});
