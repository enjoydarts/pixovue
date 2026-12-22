import { DatabaseSync } from 'node:sqlite';
import type { Aggregate } from '../../server/src/internet-health/aggregate.ts';
import type { Probe } from '../../server/src/internet-health/cohort.ts';
import type { BaselineSample } from '../../server/src/internet-health/baseline.ts';
import type { RegionState } from '../../server/src/internet-health/state.ts';
import type { RegionHealth } from '../../server/src/internet-health/contract.ts';

export interface StoredCohort { country: string; af: 4 | 6; metadataAt: number; probes: Probe[] }

export class CollectorStorage {
  readonly db: DatabaseSync;

  constructor(path: string) {
    this.db = new DatabaseSync(path);
    this.db.exec(`
      PRAGMA journal_mode=WAL;
      PRAGMA synchronous=FULL;
      PRAGMA foreign_keys=ON;
      PRAGMA busy_timeout=5000;
      CREATE TABLE IF NOT EXISTS cohort_metadata (
        country TEXT NOT NULL CHECK(length(country)=2),
        af INTEGER NOT NULL CHECK(af IN (4,6)),
        metadata_at INTEGER NOT NULL,
        PRIMARY KEY(country,af)
      ) WITHOUT ROWID;
      CREATE TABLE IF NOT EXISTS collector_meta (key TEXT PRIMARY KEY, value INTEGER NOT NULL) WITHOUT ROWID;
      CREATE TABLE IF NOT EXISTS selected_probe (
        country TEXT NOT NULL,
        af INTEGER NOT NULL,
        probe_id INTEGER NOT NULL,
        asn INTEGER NOT NULL,
        PRIMARY KEY(country,af,probe_id),
        FOREIGN KEY(country,af) REFERENCES cohort_metadata(country,af) ON DELETE CASCADE
      ) WITHOUT ROWID;
      CREATE TABLE IF NOT EXISTS root_window_aggregate (
        country TEXT NOT NULL,
        af INTEGER NOT NULL,
        measurement_id INTEGER NOT NULL,
        cohort_version TEXT NOT NULL,
        window_end INTEGER NOT NULL,
        aggregate_json TEXT NOT NULL,
        PRIMARY KEY(country,af,measurement_id,cohort_version,window_end)
      ) WITHOUT ROWID;
      CREATE INDEX IF NOT EXISTS root_window_baseline ON root_window_aggregate(country,af,measurement_id,cohort_version,window_end);
      CREATE INDEX IF NOT EXISTS root_window_expiry ON root_window_aggregate(window_end);
      CREATE TABLE IF NOT EXISTS region_state (
        country TEXT NOT NULL,
        af INTEGER NOT NULL,
        cohort_version TEXT NOT NULL,
        state_json TEXT NOT NULL,
        PRIMARY KEY(country,af,cohort_version)
      ) WITHOUT ROWID;
      CREATE TABLE IF NOT EXISTS latest_region (
        country TEXT NOT NULL,
        af INTEGER NOT NULL,
        cohort_version TEXT NOT NULL,
        window_end INTEGER NOT NULL,
        fetched_at INTEGER NOT NULL,
        as_of INTEGER,
        region_json TEXT NOT NULL,
        PRIMARY KEY(country,af)
      ) WITHOUT ROWID;
      CREATE TABLE IF NOT EXISTS ingest_outbox (
        country TEXT NOT NULL,
        af INTEGER NOT NULL,
        window_end INTEGER NOT NULL,
        record_json TEXT NOT NULL,
        attempts INTEGER NOT NULL DEFAULT 0,
        next_attempt INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY(country,af,window_end)
      ) WITHOUT ROWID;
    `);
  }

  replaceCohort(country: string, af: 4 | 6, metadataAt: number, probes: readonly Probe[]): void {
    this.db.exec('BEGIN IMMEDIATE');
    try {
      this.db.prepare(`INSERT INTO cohort_metadata(country,af,metadata_at) VALUES(?1,?2,?3)
        ON CONFLICT(country,af) DO UPDATE SET metadata_at=excluded.metadata_at`).run(country, af, metadataAt);
      this.db.prepare('DELETE FROM selected_probe WHERE country=?1 AND af=?2').run(country, af);
      const insert = this.db.prepare('INSERT INTO selected_probe(country,af,probe_id,asn) VALUES(?1,?2,?3,?4)');
      for (const probe of probes) insert.run(country, af, probe.id, probe.asn);
      this.db.exec('COMMIT');
    } catch (error) {
      this.db.exec('ROLLBACK');
      throw error;
    }
  }

  cohorts(): StoredCohort[] {
    const metadata = this.db.prepare('SELECT country,af,metadata_at FROM cohort_metadata ORDER BY country,af').all() as
      Array<{ country: string; af: number; metadata_at: number }>;
    const probes = this.db.prepare('SELECT country,af,probe_id,asn FROM selected_probe ORDER BY country,af,probe_id').all() as
      Array<{ country: string; af: number; probe_id: number; asn: number }>;
    return metadata.map((row) => ({ country: row.country, af: row.af as 4 | 6, metadataAt: row.metadata_at,
      probes: probes.filter((probe) => probe.country === row.country && probe.af === row.af)
        .map((probe) => ({ id: probe.probe_id, country: row.country, af: row.af as 4 | 6,
          asn: probe.asn, metadataAt: row.metadata_at })) }));
  }

  lastMetadataAt(): number {
    const row = this.db.prepare('SELECT MAX(metadata_at) AS at FROM cohort_metadata').get() as { at: number | null };
    return row.at ?? 0;
  }

  scanCompletedAt(): number {
    const row = this.db.prepare("SELECT value FROM collector_meta WHERE key='cohort_scan_completed_at'").get() as { value: number } | undefined;
    return row?.value ?? 0;
  }

  markScanCompleted(at: number): void {
    this.db.prepare("INSERT INTO collector_meta(key,value) VALUES('cohort_scan_completed_at',?1) ON CONFLICT(key) DO UPDATE SET value=excluded.value").run(at);
  }

  saveAggregate(aggregate: Aggregate): void {
    this.db.prepare(`INSERT INTO root_window_aggregate(country,af,measurement_id,cohort_version,window_end,aggregate_json)
      VALUES(?1,?2,?3,?4,?5,?6) ON CONFLICT(country,af,measurement_id,cohort_version,window_end)
      DO UPDATE SET aggregate_json=excluded.aggregate_json`).run(aggregate.country, aggregate.af,
        aggregate.msm, aggregate.cohortVersion, aggregate.windowEnd, JSON.stringify(aggregate));
  }

  baselineSamples(country: string, af: 4 | 6, measurementId: number, cohortVersion: string, now: number): BaselineSample[] {
    const rows = this.db.prepare(`SELECT aggregate_json FROM root_window_aggregate
      WHERE country=?1 AND af=?2 AND measurement_id=?3 AND cohort_version=?4 AND window_end>=?5
      ORDER BY window_end DESC LIMIT 3000`).all(country, af, measurementId, cohortVersion, now - 28 * 86400) as
      Array<{ aggregate_json: string }>;
    return rows.map(({ aggregate_json }) => {
      const value = JSON.parse(aggregate_json) as Aggregate;
      return { country: value.country, af: value.af, msm: value.msm, cohortVersion: value.cohortVersion,
        windowEnd: value.windowEnd, p50: value.p50, lossPct: value.lossPct, quality: value.quality,
        candidate: value.candidate, anomaly: value.candidate !== 'none' };
    });
  }

  saveRegionState(country: string, af: 4 | 6, cohortVersion: string, state: RegionState): void {
    this.db.prepare(`INSERT INTO region_state(country,af,cohort_version,state_json) VALUES(?1,?2,?3,?4)
      ON CONFLICT(country,af,cohort_version) DO UPDATE SET state_json=excluded.state_json`)
      .run(country, af, cohortVersion, JSON.stringify(state));
  }

  regionState(country: string, af: 4 | 6, cohortVersion: string): RegionState | null {
    const row = this.db.prepare(`SELECT state_json FROM region_state WHERE country=?1 AND af=?2 AND cohort_version=?3`)
      .get(country, af, cohortVersion) as { state_json: string } | undefined;
    return row ? JSON.parse(row.state_json) as RegionState : null;
  }

  queueRegion(record: {country: string;af: 4|6;windowEnd: number;fetchedAt: number;asOf: number|null;cohortVersion: string;region: RegionHealth}): boolean {
    const json=JSON.stringify(record.region);
    const prior=this.db.prepare('SELECT window_end,region_json FROM latest_region WHERE country=?1 AND af=?2')
      .get(record.country,record.af) as {window_end:number;region_json:string}|undefined;
    if(prior&&(prior.window_end>record.windowEnd||(prior.window_end===record.windowEnd&&prior.region_json===json)))return false;
    if(prior&&prior.window_end===record.windowEnd&&prior.region_json!==json) {
      // Same-window correction replaces the durable payload so retries publish only current state.
    }
    this.db.exec('BEGIN IMMEDIATE');
    try{
      this.db.prepare(`INSERT INTO latest_region(country,af,cohort_version,window_end,fetched_at,as_of,region_json)
        VALUES(?1,?2,?3,?4,?5,?6,?7) ON CONFLICT(country,af) DO UPDATE SET cohort_version=excluded.cohort_version,
        window_end=excluded.window_end,fetched_at=excluded.fetched_at,as_of=excluded.as_of,region_json=excluded.region_json
        WHERE latest_region.window_end<=excluded.window_end`).run(record.country,record.af,record.cohortVersion,record.windowEnd,record.fetchedAt,record.asOf,json);
      this.db.prepare(`INSERT INTO ingest_outbox(country,af,window_end,record_json) VALUES(?1,?2,?3,?4)
        ON CONFLICT(country,af,window_end) DO UPDATE SET record_json=excluded.record_json`).run(record.country,record.af,record.windowEnd,JSON.stringify(record));
      this.db.exec('COMMIT');
      return true;
    }catch(error){this.db.exec('ROLLBACK');throw error;}
  }

  pendingRegions(now: number, limit = 40): Array<{country:string;af:4|6;windowEnd:number;record_json:string;attempts:number}> {
    return this.db.prepare(`SELECT o.country,o.af,o.window_end AS windowEnd,o.record_json,o.attempts FROM ingest_outbox o
      WHERE o.next_attempt<=?1 AND o.window_end=(SELECT MAX(i.window_end) FROM ingest_outbox i
        WHERE i.country=o.country AND i.af=o.af)
      ORDER BY o.window_end,o.country,o.af LIMIT ?2`).all(now,limit) as
      Array<{country:string;af:4|6;windowEnd:number;record_json:string;attempts:number}>;
  }

  acknowledgeRegions(rows: readonly {country:string;af:4|6;windowEnd:number}[]): void {
    const remove=this.db.prepare('DELETE FROM ingest_outbox WHERE country=?1 AND af=?2 AND window_end=?3');
    for(const row of rows)remove.run(row.country,row.af,row.windowEnd);
  }

  deferRegions(rows: readonly {country:string;af:4|6;windowEnd:number}[], now: number, delay: number): void {
    const update=this.db.prepare(`UPDATE ingest_outbox SET attempts=attempts+1,next_attempt=?4
      WHERE country=?1 AND af=?2 AND window_end=?3`);
    for(const row of rows)update.run(row.country,row.af,row.windowEnd,now+delay);
  }

  prune(now: number): void {
    this.db.prepare('DELETE FROM root_window_aggregate WHERE window_end<?1').run(now - 28 * 86400);
    this.db.prepare('DELETE FROM ingest_outbox WHERE window_end<?1').run(now-2*3600);
  }

  checkpointAndClose(): void {
    this.db.exec('PRAGMA wal_checkpoint(TRUNCATE)');
    this.db.close();
  }
}
