import type { Config } from '@pixovue/contracts';
import type { Metric } from './format';

export interface AlertEvent {
  id: string;
  severity: 'info' | 'warn' | 'critical';
  label: string;
  value: string;
  createdAt: string;
  expiresAt: string;
}
export interface AlertState {
  co2AboveSince?: string;
  co2LastSentAt?: string;
  sentKeys?: string[];
}
export interface AlertEvaluation {
  alerts: AlertEvent[];
  state: AlertState;
}

export function evaluateAlerts(
  metrics: Metric[],
  config: Config,
  now: Date,
  state: AlertState = {},
): AlertEvaluation {
  if (!config.alerts.enabled) return { alerts: [], state };
  const alerts: AlertEvent[] = [];
  const next: AlertState = {
    ...state,
    sentKeys: [...(state.sentKeys ?? [])].slice(-1024),
  };
  const jstDate = new Intl.DateTimeFormat('en-CA', {
    timeZone: 'Asia/Tokyo',
    year: 'numeric',
    month: '2-digit',
    day: '2-digit',
  }).format(now);
  const byId = new Map(metrics.map((metric) => [metric.id, metric]));
  const emit = (
    key: string,
    severity: AlertEvent['severity'],
    label: string,
    value: string,
    ttlMs = 15 * 60_000,
  ) => {
    if (next.sentKeys!.includes(key)) return;
    next.sentKeys!.push(key);
    alerts.push({
      id: key.slice(0, 64),
      severity,
      label,
      value,
      createdAt: now.toISOString(),
      expiresAt: new Date(now.getTime() + ttlMs).toISOString(),
    });
  };
  for (const [id, costId, budget, period] of [
    [
      'sifto.cost.today',
      'sifto.cost.today',
      config.budgets.siftoDailyMicros,
      'day',
    ],
    [
      'sifto.cost.month',
      'sifto.cost.month',
      config.budgets.siftoMonthlyMicros,
      'month',
    ],
    ['cf.cost', 'cf.cost', config.budgets.cloudflareMonthlyMicros, 'month'],
  ] as const) {
    const metric = byId.get(costId);
    if (
      !metric ||
      metric.quality !== 'ok' ||
      Date.parse(metric.freshUntil) <= now.getTime() ||
      metric.value === null ||
      typeof metric.value !== 'number' ||
      budget === null ||
      budget <= 0
    )
      continue;
    const periodKey = period === 'day' ? jstDate : jstDate.slice(0, 7);
    if (metric.periodKey !== periodKey) continue;
    const pct = (metric.value / budget) * 100;
    const thresholds =
      id === 'cf.cost'
        ? config.alerts.cfThresholdPct
        : config.alerts.siftoThresholdPct;
    for (const threshold of thresholds)
      if (pct >= threshold)
        emit(
          `budget-${id}-${period}-${periodKey}-${threshold}`,
          threshold >= 100 ? 'critical' : 'warn',
          id === 'cf.cost' ? 'CF' : 'SIFTO',
          `${Math.round(threshold)}% LIMIT`,
        );
  }
  const co2 = byId.get('indoor.co2');
  const co2Fresh =
    co2 &&
    co2.quality === 'ok' &&
    Date.parse(co2.freshUntil) > now.getTime() &&
    typeof co2.value === 'number';
  if (
    !co2Fresh ||
    (co2 &&
      typeof co2.value === 'number' &&
      co2.value < config.alerts.co2WarnPpm)
  ) {
    delete next.co2AboveSince;
  } else if (co2 && typeof co2.value === 'number') {
    next.co2AboveSince ??= co2.observedAt ?? now.toISOString();
    const sustained =
      now.getTime() - Date.parse(next.co2AboveSince) >= 5 * 60_000;
    const cooldownPassed =
      !next.co2LastSentAt ||
      now.getTime() - Date.parse(next.co2LastSentAt) >= 30 * 60_000;
    if (sustained && cooldownPassed) {
      const critical = co2.value >= config.alerts.co2CriticalPpm;
      emit(
        `co2-${critical ? 'critical' : 'warn'}-${next.co2AboveSince}`,
        critical ? 'critical' : 'warn',
        'CO2',
        `${Math.round(co2.value)}PPM`,
      );
      if (alerts.some((alert) => alert.label === 'CO2'))
        next.co2LastSentAt = now.toISOString();
    }
  }
  for (const metric of metrics) {
    if (!config.alerts.marketEnabled) break;
    if (!metric.id.startsWith('index.') && !metric.id.startsWith('fx.'))
      continue;
    if (
      metric.quality !== 'ok' ||
      !metric.sessionStatus ||
      metric.sessionStatus !== 'open' ||
      Date.parse(metric.freshUntil) <= now.getTime() ||
      metric.changePct == null
    )
      continue;
    const limit = metric.id.startsWith('fx.') ? 1 : 3;
    if (Math.abs(metric.changePct) >= limit)
      emit(
        `market-${metric.id}-${metric.dataDate ?? now.toISOString().slice(0, 10)}-${Math.sign(metric.changePct)}`,
        'warn',
        metric.id.slice(0, 12).toUpperCase(),
        `${metric.changePct >= 0 ? '+' : ''}${metric.changePct.toFixed(1)}%`,
      );
  }
  const event = byId.get('event.macro');
  const scheduled = event?.extra?.nextEvent as
    | { status?: string; scheduledAtUtc?: string; kind?: string }
    | undefined;
  const eventAt =
    scheduled?.status === 'scheduled' &&
    typeof scheduled.scheduledAtUtc === 'string'
      ? Date.parse(scheduled.scheduledAtUtc)
      : NaN;
  if (
    config.alerts.macroEnabled &&
    event &&
    Number.isFinite(eventAt) &&
    event.value !== null &&
    (scheduled?.kind === 'CPI' ||
      scheduled?.kind === 'FOMC' ||
      scheduled?.kind === 'JOBS') &&
    event.quality === 'ok' &&
    event.extra?.partial === false &&
    Date.parse(event.freshUntil) > now.getTime()
  ) {
    const minutes = (eventAt - now.getTime()) / 60_000;
    for (const offset of [30, 5, 0])
      if (minutes <= offset && minutes > offset - 1)
        emit(
          `event-${scheduled.kind}-${eventAt}-${offset}`,
          'info',
          'EVENT',
          `${scheduled.kind} ${offset ? `IN ${offset}M` : 'NOW'}`,
        );
  }
  const warning = byId.get('weather.warning');
  if (
    config.alerts.warningEnabled &&
    warning &&
    warning.quality === 'ok' &&
    warning.value !== null &&
    Date.parse(warning.freshUntil) > now.getTime() &&
    Date.parse(warning.expiresAt) > now.getTime() &&
    (warning.extra?.warningLevel === 'warning' ||
      warning.extra?.warningLevel === 'emergency') &&
    typeof warning.extra?.warningAlertKey === 'string'
  )
    emit(
      `warning-${warning.extra.warningAlertKey}`,
      'critical',
      'WEATHER',
      String(warning.value).slice(0, 12),
    );
  return { alerts, state: next };
}
