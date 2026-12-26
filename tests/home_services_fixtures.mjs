import {
  journeyV2Fixture,
  costV2Fixture,
  myInfraV2Fixture,
  journeyElevationV2Fixture,
} from '../server/src/v2-fixtures.ts';
import { unavailable } from '../server/src/types.ts';

const now = new Date('2026-12-20T12:00:00Z');
const fixtures = [
  journeyV2Fixture(now, true),
  costV2Fixture(now),
  myInfraV2Fixture(now),
  journeyElevationV2Fixture(now, '2026-12-20'),
  unavailable('geologkit', now),
];
process.stdout.write(JSON.stringify(fixtures));
