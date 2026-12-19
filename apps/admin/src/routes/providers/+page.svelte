<script lang="ts">
  import { resolve } from '$app/paths';
  import { enhance } from '$app/forms';
  let { data, form } = $props();
  const sources: Record<
    string,
    { label: string; url: string; detail: string }
  > = {
    'eodhd-quotes': {
      label: 'FX・株価指数 · EODHD',
      url: 'https://eodhd.com/financial-apis/live-ohlcv-stocks-api',
      detail: '遅延価格・確認済み営業日の日次終値。銘柄単位のAPI使用量を計上。',
    },
    'eodhd-metals': {
      label: '金・銀 · EODHD',
      url: 'https://eodhd.com/financial-apis/api-limits',
      detail: '日次終値（USD / トロイオンス）。',
    },
    'eodhd-oil': {
      label: 'WTI原油 · EODHD / FRED',
      url: 'https://eodhd.com/financial-apis/commodities-api-historical-prices-for-oil-gas-metals-agriculture-beta',
      detail: 'Cushingの現物日次価格（USD/バレル）。公表遅延あり。',
    },
    coingecko: {
      label: '暗号資産 · bitbank / CoinGecko',
      url: 'https://github.com/bitbankinc/bitbank-api-docs/blob/master/public-api_JP.md',
      detail:
        'JPY取引所価格・24時間変動率。CoinGeckoのDemoキーを設定すると集約価格を使用。',
    },
    treasury: {
      label: '米国債利回り · US Treasury',
      url: 'https://home.treasury.gov/treasury-daily-interest-rate-xml-feed',
      detail: '最新公表日の日次パー利回り。',
    },
    'market-calendar': {
      label: '市場営業日 · JPX / NYSE / Nasdaq',
      url: 'https://www.nyse.com/trade/hours-calendars',
      detail:
        '公式の2026・2027年の現物通常取引時間。臨時休場は別途確認が必要。',
    },
    'jquants-topix': {
      label: 'TOPIX · J-Quants',
      url: 'https://jpx-jquants.com/en/spec/idx-bars-daily-topix',
      detail: '確定日次終値・営業日照合済み騰落率。',
    },
    'jma-warning': {
      label: '気象警報 · 気象庁',
      url: 'https://www.data.jma.go.jp/developer/xml/feed/regular.xml',
      detail:
        '気象庁の全国警報・注意報の定期集約。位置が不明または境界付近では不明と表示します。',
    },
    'macro-calendar': {
      label: '経済指標予定 · FRB / BLS / NY Fed',
      url: 'https://www.federalreserve.gov/monetarypolicy/fomccalendars.htm',
      detail:
        '米金融政策決定・CPI・雇用統計の公表予定。BLS取得失敗時はニューヨーク連銀の公式カレンダーを利用。',
    },
    sifto: {
      label: '費用・処理・評価 · Sifto',
      url: 'https://sifto.net/settings',
      detail:
        'JST当日・当月の保存済み推計費用、処理件数、評価の集計。専用読み取りトークンが必要。',
    },
    'cloudflare-billing': {
      label: '従量課金 · Cloudflare',
      url: 'https://developers.cloudflare.com/billing/manage/billable-usage/',
      detail:
        '現在のメーター課金の報告値。請求全体は対象外。Billing Readの専用トークンが必要。',
    },
    'cloudflare-d1': {
      label: 'D1利用量 · Cloudflare',
      url: 'https://developers.cloudflare.com/d1/observability/metrics-analytics/',
      detail: 'UTC月初から現在までのアカウント全体の行数。',
    },
  };
</script>

<svelte:head><title>Pixovue | Providers</title></svelte:head>
<div class="wrap">
  <a href={resolve('/')}>← Overview</a>
  <h1>Data providers</h1>
  <p>
    有効化したデータ提供元だけが定期取得されます。未確認の連携は無効のままです。
  </p>
  <section class="location">
    <h2>位置情報</h2>
    <p>
      現在の位置ソース {data.location.quality === 'vistink'
        ? 'Vistink'
        : data.location.quality === 'manual'
          ? '手動'
          : data.location.quality === 'stale'
            ? 'Vistink（更新待ち）'
            : '未取得'}{data.location.label ? ' · ' + data.location.label : ''}
    </p>
    {#if data.location.observedAt}<p>
        位置の最終更新 {new Date(data.location.observedAt).toLocaleString(
          'ja-JP',
          { timeZone: 'Asia/Tokyo' },
        )}
      </p>{/if}
    <p>
      Vistinkから位置を取得します。必要に応じて手動の予備地点も設定できます。
    </p>
    <form method="POST" action="?/saveLocation" use:enhance>
      <input
        type="hidden"
        name="expectedRevision"
        value={data.config.revision}
      /><label
        >緯度 <input
          name="lat"
          type="number"
          min="-90"
          max="90"
          step="any"
          defaultValue={data.config.location.fallback?.lat ?? ''}
          required
        /></label
      ><label
        >経度 <input
          name="lon"
          type="number"
          min="-180"
          max="180"
          step="any"
          defaultValue={data.config.location.fallback?.lon ?? ''}
          required
        /></label
      ><label
        >場所名 <input
          name="label"
          maxlength="80"
          defaultValue={data.config.location.fallback?.label ?? ''}
          required
        /></label
      ><label
        ><input
          type="checkbox"
          name="override"
          defaultChecked={data.config.location.override}
        /> 手動位置を優先する</label
      ><button>位置を保存</button>
    </form>
    {#if form?.locationSaved}<p role="status">位置を保存しました</p>{/if}
  </section>
  {#each data.providers ?? [] as provider (provider.id)}
    {@const weatherProvider = provider.id === 'open-meteo-weather'}
    {@const aqiProvider = provider.id === 'open-meteo-aqi'}
    {@const vistinkProvider = provider.id === 'vistink-location'}
    {@const fixtureProvider = provider.id === 'fixture.weather'}
    {@const verified = provider.verified === true}
    {@const source = sources[provider.id]}
    <article>
      <div>
        <b
          >{weatherProvider
            ? '天気 · Open-Meteo'
            : aqiProvider
              ? '屋外 AQI · Open-Meteo'
              : vistinkProvider
                ? '位置情報 · Vistink'
                : fixtureProvider
                  ? '天気 · ローカル fixture'
                  : (source?.label ?? provider.id)}</b
        >
        <p>
          {provider.enabled ? '有効' : verified ? '無効' : '未確認・無効'} · 最終失敗
          {provider.failCount ?? 0} 回
        </p>
        <p>
          最小取得間隔 {provider.minIntervalSec ?? 60} 秒 · 今日
          {provider.callsToday ?? 0} 回 / 上限 {provider.dailyQuota ?? '—'}
          {#if provider.unitsToday != null}
            · API単位 {provider.unitsToday}{/if}
        </p>
        {#if weatherProvider || aqiProvider}<small
            >出典 <a
              href="https://open-meteo.com/"
              rel="noreferrer"
              target="_blank">Open-Meteo</a
            >{aqiProvider ? ' / Copernicus CAMS' : ''} · CC BY 4.0 · 無料APIは非商用向け。</small
          >{/if}
        {#if fixtureProvider}<small
            >fixture データ · 実際の天気情報ではありません。</small
          >{/if}
        {#if source}<small
            >出典
            <!-- eslint-disable-next-line svelte/no-navigation-without-resolve -->
            <a href={source.url} rel="noreferrer" target="_blank"
              >{source.label}</a
            >
            · {source.detail}</small
          >{/if}
      </div>
      <form method="POST" action="?/save" use:enhance>
        <input type="hidden" name="id" value={provider.id} /><label
          ><input
            type="checkbox"
            name="enabled"
            checked={provider.enabled}
            disabled={!verified}
          /> 有効</label
        ><label
          >間隔 秒 <input
            type="number"
            name="intervalSec"
            min={provider.minIntervalSec ?? 60}
            disabled={!verified}
            value={provider.intervalSec ?? provider.minIntervalSec ?? 60}
          /></label
        ><label
          >日次上限 <input
            type="number"
            name="dailyQuota"
            min="1"
            max={provider.maxDailyQuota}
            disabled={!verified}
            value={provider.dailyQuota ?? 100}
          /></label
        >{#if weatherProvider || aqiProvider}
          <label class="terms"
            ><input
              type="checkbox"
              name="termsAccepted"
              checked={Boolean(provider.enabled)}
              disabled={!verified}
            />
            <span
              ><a
                href="https://open-meteo.com/en/terms"
                target="_blank"
                rel="noreferrer">利用条件</a
              >を確認し、非商用利用に同意する</span
            >
          </label>
        {/if}<button disabled={!verified}>保存</button>
      </form>
      <form method="POST" action="?/test" use:enhance>
        <input type="hidden" name="id" value={provider.id} /><button
          disabled={!verified}>Test</button
        >
      </form>
      <form method="POST" action="?/refresh" use:enhance>
        <input type="hidden" name="id" value={provider.id} /><button
          disabled={!verified}>Refresh</button
        >
      </form>
    </article>{/each}{#if form?.message}<p role="alert">
      {form.message}
    </p>{/if}{#if form?.result}<p>
      Test result: {form.result.ok ? 'passed' : 'not available'}
      {form.result.fixture ? '(fixture)' : ''}
    </p>{/if}
</div>

<style>
  :global(body) {
    background: #0c1015;
    color: #eef2f6;
    font: 15px system-ui;
  }
  .wrap {
    max-width: 850px;
    margin: auto;
    padding: 36px 24px;
  }
  a {
    color: #9aa8b5;
  }
  h1 {
    margin: 25px 0 3px;
  }
  p {
    color: #8e9aa5;
  }
  article {
    display: flex;
    align-items: center;
    gap: 18px;
    padding: 17px;
    margin: 8px 0;
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 9px;
  }
  label {
    display: flex;
    align-items: center;
    gap: 5px;
    font-size: 12px;
  }
  label input[type='number'] {
    width: 72px;
    background: #0c1015;
    color: #eef2f6;
    border: 1px solid #34414c;
    border-radius: 6px;
    padding: 6px;
  }
  .location {
    margin: 20px 0;
    padding: 18px;
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 9px;
  }
  .location form {
    display: flex;
    flex-wrap: wrap;
    gap: 12px;
    align-items: end;
  }
  .location label {
    display: grid;
    gap: 5px;
    font-size: 12px;
  }
  .location input {
    background: #0c1015;
    color: #eef2f6;
    border: 1px solid #34414c;
    border-radius: 6px;
    padding: 7px;
  }
  small {
    color: #8795a1;
    font-size: 11px;
  }
  article div {
    flex: 1;
  }
  .terms {
    max-width: 170px;
    margin: 5px 0;
  }
  button {
    background: #19232c;
    color: #eef2f6;
    border: 1px solid #34414c;
    border-radius: 7px;
    padding: 8px 13px;
  }
</style>
