.pragma library

// Natural Earth 1:50m Admin 0 Countries v5.1.1, public domain. See the source
// digest in firmware/pixovue/InfraWorldData.hpp. To regenerate, take the
// CountryPoint countries[] entries produced by tools/generate_infra_world.py,
// preserve their order, and encode each as ISO code + four-digit x + three-digit y.
// The decoder applies the generator's inverse equirectangular projection.
const countryPositions = Object.freeze([
    "AD0504158 AE0653219 AF0681187 AG0328243 AI0325239 AL0556163 AM0625166 AO0552340 AQ0684555 AR0322424",
    "AS0026348 AT0541141 AU0843341 AW0306258 AX0556099 AZ0633166 BA0550154 BB0335256 BD0750221 BE0513132",
    "BF0497259 BG0570158 BH0640213 BI0583311 BJ0506269 BL0325240 BM0320192 BN0818285 BO0322354 BR0362347",
    "BS0282211 BT0751208 BW0568374 BY0578121 BZ0254243 CA0193111 CD0562314 CF0557278 CG0545302 CH0523144",
    "CI0484275 CK0056371 CL0301419 CM0538275 CN0774177 CO0298286 CR0268268 CU0283228 CV0430243 CW0308259",
    "CY0592184 CZ0543134 DE0529130 DJ0618261 DK0526112 DM0330248 DO0305237 DZ0502207 EC0283306 EE0571105",
    "EG0582211 EH0465219 ER0606249 ES0490167 ET0608269 FI0576084 FJ0994359 FK0337473 FM0940277 FO0480093",
    "FR0506144 GA0532303 GB0495119 GD0329260 GE0621159 GG0493135 GH0497273 GL0395061 GM0460255 GN0473267",
    "GQ0529294 GR0561170 GS0399481 GT0249247 GU0902255 GW0459261 GY0336284 HK0817225 HM0704477 HN0258252",
    "HR0543151 HT0299237 HU0553143 ID0815300 IE0477122 IL0596195 IM0487119 IN0723227 IO0701324 IQ0618189",
    "IR0650192 IS0449083 IT0535158 JE0494136 JM0286240 JO0601196 JP0898155 KE0604299 KG0709163 KH0792258",
    "KI0981295 KM0623341 KN0326242 KP0852165 KR0856178 KW0632202 KY0274236 KZ0684140 LA0791239 LB0600187",
    "LC0331254 LI0526143 LK0724274 LR0473279 LS0578399 LT0567116 LU0517134 LV0568110 LY0548212 MA0472204",
    "MC0521154 MD0580143 ME0554158 MF0325240 MG0630363 MH0977277 MK0560161 ML0498241 MM0766236 MN0793144",
    "MO0815226 MP0903253 MR0468230 MS0327244 MT0540180 MU0660368 MV0704289 MW0594344 MX0216221 MY0784287",
    "MZ0596362 NA0548376 NC0959371 NE0527241 NF0967397 NG0522270 NI0262257 NL0515126 NO0563034 NP0731205",
    "NR0964302 NU0028364 NZ0991427 OM0658230 PA0274272 PE0289331 PF0114333 PG0901322 PH0848274 PK0695199",
    "PL0553127 PM0344144 PN0144381 PR0316239 PS0598194 PT0477168 PW0874275 PY0338378 QA0642216 RO0567147",
    "RS0558153 RU0746102 RW0583306 SA0624219 SB0945332 SC0654316 SD0583249 SE0541093 SG0788296 SH0460326",
    "SI0541146 SK0555138 SL0467272 SM0535154 SN0459252 SO0630282 SR0344287 SS0581274 ST0518299 SV0253254",
    "SX0325240 SY0607184 SZ0587389 TC0301227 TD0551249 TF0695464 TG0503271 TH0782257 TJ0697170 TL0849330",
    "TM0664170 TN0525187 TO0013371 TR0599170 TT0330265 TV0998328 TW0836221 TZ0595321 UA0586137 UG0591296",
    "US0223176 UY0345408 UZ0676162 VA0535160 VC0330256 VE0318279 VG0321239 VI0320241 VN0800247 VU0968359",
    "WF0005348 WS0021345 XK0558158 YE0632247 ZA0572395 ZM0571344 ZW0582363"
].join(" ").split(" ").reduce((result, point) => {
    result[point.slice(0, 2)] = {
        longitude: Number(point.slice(2, 6)) * 360 / 1000 - 180,
        latitude: 90 - Number(point.slice(6)) * 180 / 600
    }
    return result
}, {}))

function object(value) { return value || ({}) }
function array(value) {
    return value && typeof value !== "string" && typeof value.length === "number" ? Array.from(value) : []
}
function number(value) { return typeof value === "number" && Number.isFinite(value) }
function formatted(value, digits) {
    if (!number(value)) return "—"
    const rounded = Number(value.toFixed(digits))
    return String(rounded === 0 ? 0 : rounded)
}
function value(value, suffix, digits) {
    return number(value) ? (Number.isInteger(digits) ? formatted(value, digits) : String(value)) + (suffix || "") : "—"
}
function scaled(raw, divisor, digits, suffix) {
    return number(raw) ? formatted(raw / divisor, digits) + (suffix || "") : "—"
}
function marketPrice(priceE4) {
    if (!number(priceE4)) return "—"
    // Round the fixed-point feed directly so a price such as 1.005 becomes 1.01.
    const hundredths = Math.round(Math.abs(priceE4) / 100)
    return String((priceE4 < 0 ? -hundredths : hundredths) / 100)
}
function signedScaled(raw, divisor, digits, suffix) {
    if (!number(raw)) return "—"
    const amount = raw / divisor
    return (amount > 0 ? "+" : "") + formatted(amount, digits) + (suffix || "")
}
function point(row, key, timeKey) {
    const time = row[timeKey || "time"]
    const timestamp = typeof time === "string" && /^\d{4}-\d\d-\d\d$/.test(time) ? time + "T00:00:00Z" : time
    return {time: timestamp, calendarDate: timestamp !== time, value: row[key],
            breakBefore: row.breakBefore === true, forecast: row.kind === "forecast" || row.forecast === true}
}
// OVATION cells run north to south. Bounds are cell edges, not samples.
// Radius is normalized to the equator. Row zero touches the north pole.
function polarBand(grid, row, south) {
    if (!(grid.rows > 0) || !number(grid.north) || !number(grid.south) ||
        grid.north <= grid.south || grid.row_order && grid.row_order !== "north_to_south") return null
    const step = (grid.north - grid.south) / grid.rows
    const northEdge = grid.north - row * step
    const southEdge = northEdge - step
    const polarEdge = Math.min(90, south ? -southEdge : northEdge)
    const equatorEdge = Math.max(0, south ? -northEdge : southEdge)
    if (polarEdge <= equatorEdge) return null
    return {inner: 1 - polarEdge / 90, outer: 1 - equatorEdge / 90}
}
function marketStatus(value) {
    const code = String(value || "").toLowerCase()
    if (!code) return ""
    return ({
        official: "公式値", estimated: "推定値", realtime: "取引中", regular: "取引中",
        premarket: "取引前", "pre-market": "取引前", postmarket: "時間外", "post-market": "時間外",
        closed: "取引終了", delayed: "遅延", stale: "更新遅延", unavailable: "状態不明", unknown: "状態不明"
    })[code] || "状態確認中"
}
function metric(name, value, detail) { return {name, value, detail: detail || ""} }
function line(name, value, detail) { return {name: name || "—", value: value || "—", detail: detail || ""} }
function cpiIndexBase(definition) {
    const unit = object(definition).unit
    return typeof unit === "string" && /^\d{4}年\s*[=＝]\s*100$/.test(unit) ? unit : ""
}

function chooseIndex(caseId, selection) {
    const number = /-(\d+)$/.exec(caseId)
    return number ? Math.max(0, Number(number[1]) - 1) : selection
}

function present(family, caseId, snapshot, selection) {
    const alternate = caseId.startsWith("infra-aws-detail") ? "infra-regions" :
        caseId.startsWith("infra-event-detail") ? "infra-event" : ""
    const key = alternate || ({satellite: "earth", "day-night": "astronomy"})[family] || family
    const scene = object(snapshot[key])
    const p = object(scene.payload)
    const firstIndex = Math.max(0, chooseIndex(caseId, selection))
    const model = {label: "", main: "", note: "", info: [], rows: [], points: [], map: [],
                   overview: null,
                   status: scene.status || "", reasonCode: scene.reasonCode || "",
                   hasPayload: !!scene.payload,
                   source: p.attribution || scene.source || "",
                   observed: scene.observedAt || "", fetched: scene.fetchedAt || "",
                   unit: "", gap: 0, log: false, content: "monitor", title: ""}
    const index = chooseIndex(caseId, selection)
    if (family === "earth") {
        model.content = "map"
        model.map = array(p.events)
        if (caseId === "earth-detail")
            model.rows = model.map.map(row => line(row.title, earthCategory(row.category), row.observed_at))
        if (number(p.total)) model.info = [metric("公開事象", value(p.total, " 件"))]
        model.info = model.info.concat(array(p.category_counts).slice(0, 5)
            .map(item => metric(earthCategory(item.category), value(item.count, " 件"))))
        const event = model.map[index]
        if (event && (caseId.endsWith("-detail") || selection >= 0)) {
            model.note = event.title || ""
            model.info = [metric("現象", earthCategory(event.category), event.title),
                          metric("観測", event.observed_at || "—")]
        }
    } else if (family === "satellite" || family === "day-night" || family === "infra-world" || family === "internet-health") {
        model.content = "map"
        const data = family === "satellite" ? object(p.satellite) : p
        if (family === "satellite") {
            model.status = scene.imageStatus || data.status || model.status
            model.note = data.attribution || ""
            model.source = data.attribution || model.source
            model.observed = data.observed_at || ""
            model.image = model.status === "fresh" ? scene.imagePath || "" : ""
            model.content = "satellite"
        }
        if (family === "day-night") {
            model.info = [metric("日の出", p.sunrise || "—"), metric("日の入り", p.sunset || "—")]
            model.note = "昼夜境界の計算表示"
        }
        if (family === "internet-health") {
            const countries = array(p.countries)
            model.info = [metric("観測対象地域", value(countries.length, " 件")),
                          metric("観測終了", p.windowEnd || "—")]
            for (const region of countries) {
                for (const version of ["v4", "v6"]) {
                    const current = object(region[version])
                    for (const root of array(current.roots)) {
                        const loss = number(root[4]) && root[4] > 0 && number(root[5]) ?
                            scaled(root[4] - root[5], root[4] / 100, 1, "% 損失") : "損失不明"
                        model.rows.push(line(region.cc + " · IP" + version + " · DNS " + root[0],
                            value(root[6], " ms"), [value(root[2], " 観測点"), loss].join("  ·  ")))
                    }
                }
            }
            const observedCountries = countries.filter(region =>
                ["v4", "v6"].some(version => array(object(region[version]).roots).some(root => root[2] > 0)))
            model.map = countryMarkers(observedCountries.map(region => region.cc))
            model.note = "国・地域の代表点 · 観測点の位置ではありません"
            if (model.map[selection]) model.note = model.map[selection].code + " · " + model.note
            if (caseId.endsWith("-detail")) model.content = "monitor"
        } else if (family === "infra-world") {
            const events = array(data.events)
            const affectedCountries = events.reduce((codes, event) => codes.concat(array(event.countries)), [])
            model.map = countryMarkers(affectedCountries)
            model.note = "影響が公表された国・地域の代表点"
            if (data.events && typeof data.events.length === "number") {
                const count = new Set(affectedCountries.filter(code => typeof code === "string" && code.trim())).size
                model.info = [metric("公表地域", value(count, " 件"))]
            }
            const selected = model.map[selection]
            if (selected) {
                model.note = selected.code + " · " + model.note
                model.info = events.filter(event => array(event.countries).includes(selected.code)).slice(0, 4)
                    .map(event => metric(event.title, infraState(event.severity)))
            }
            if (caseId.endsWith("-detail")) {
                model.content = "monitor"
                model.rows = events.map(row =>
                    line(row.title || row.name, infraState(row.severity), array(row.countries).join(" / ")))
            }
        }
    } else if (family === "space-weather") {
        model.content = "metric"
        const kp = object(p.kp), ray = object(p.xray), wind = object(p.solar_wind), field = object(p.magnetic_field)
        const report = object(scene.nictReport), nict = object(p.nict), proton = object(p.proton)
        model.gaugeValue = kp.value
        model.label = "地磁気活動 Kp"
        model.main = scaled(kp.value, 1, 1)
        model.unit = "Kp"
        model.title = "地磁気活動の推移"
        model.note = ({observed: "観測", estimated: "推定", forecast: "予報"})[kp.kind] || ""
        if (number(kp.value) && kp.value >= 5) model.note += " · G" + Math.min(5, Math.floor(kp.value) - 4) + " 相当"
        if (caseId.endsWith("history-detail")) {
            model.points = array(kp.history).map(row => point(row, "value"))
            model.title = "地磁気活動の観測履歴"
        }
        if (!caseId.endsWith("history-detail"))
            model.points = array(kp.history).concat(array(kp.forecast)).map(row => point(row, "value"))
        model.info = [metric("GOES X線", ray.class || "—", ray.observed_at),
                      metric("太陽風速度", value(wind.speed_km_s, " km/s", 1), wind.observed_at),
                      metric("Bz", value(field.bz_nt, " nT", 1), field.observed_at),
                      metric("GOES 陽子束", value(proton.pfu, " pfu", 1), eventTime(proton.observedAt))]
        if (caseId === "space-detail-observation-1") {
            model.label = "GOES X線"
            model.main = ray.class || "—"
            model.unit = "W/m²"
            model.title = "X線フラックス"
            model.note = "対数軸"
            model.log = true
            model.points = array(ray.history).map(row => point(row, "flux_w_m2"))
        } else if (caseId === "space-detail-observation-2") {
            model.label = "太陽風速度"
            model.main = value(wind.speed_km_s, " km/s", 1)
            model.title = ""
            model.points = []
        } else if (caseId === "space-detail-observation-3") {
            model.label = "GOES 陽子束（10 MeV 以上）"
            model.main = value(proton.pfu, " pfu", 1)
            model.unit = "pfu"
            model.title = "陽子束の観測履歴"
            model.note = number(proton.pfu) ? "観測" : "観測値を取得できません"
            model.points = array(proton.history).map(row => ({time: eventTime(row.at), value: row.pfu}))
            model.observed = eventTime(proton.observedAt)
        } else if (caseId.includes("aurora")) {
            const aurora = object(p.aurora)
            model.content = "aurora"
            model.note = caseId.endsWith("-south") ? "南半球  ·  モデル予報" : "北半球  ·  モデル予報"
            model.grid = aurora.grid
            model.status = aurora.status || model.status
            model.south = caseId.endsWith("-south")
            model.info = [metric("モデル時刻", aurora.model_at || "—"),
                          metric("予測時刻", aurora.forecast_at || "—")]
        } else if (caseId.includes("nict") || caseId.includes("alert") || caseId.endsWith("interrupt")) {
            model.content = "monitor"
            const alerts = object(snapshot["space-weather-alert"])
            const data = object(alerts.payload)
            model.source = alerts.source || model.source
            model.status = alerts.status || ""
            if (caseId.includes("nict")) {
                model.source = "NICT"
                const stations = array(nict.stations)
                model.status = stations.length ? scene.status : "unavailable"
                model.rows = stations.map(row =>
                    line(row.station, value(row.foF2MHz, " MHz", 1),
                         [dataState(row.quality) || row.quality, publicationTime(row.observedAt)].filter(Boolean).join(" · ")))
                model.note = report.label || "観測局ごとの電離圏観測"
                model.info = [metric("日報発表", publicationTime(report.issuedAt) || "—"),
                              metric("日報受領", publicationTime(report.receivedAt) || "—")]
            } else {
                const active = array(data.active), recent = array(data.recent)
                model.note = caseId.endsWith("interrupt") ? "宇宙天気速報" : "公表速報と観測の推定"
                model.rows = (caseId.endsWith("interrupt") ? active : active.concat(recent)).map(row => line(
                    row.summaryJa || row.family, (row.origin === "official" ? "公式" : "推定") + " · " + (({alert:"発表中", ended:"終了", watch:"監視中"})[row.lifecycle] || row.lifecycle || ""),
                    eventTime(row.issuedAt)))
            }
        }
    } else if (family === "indoor") {
        model.content = "metric"
        model.label = "室温"
        model.main = value(p.temperatureC, " °C", 1)
        const comparison = object(p.comparison)
        model.info = [metric("湿度", value(p.humidityPct, " %", 0))]
        if (number(comparison.deltaC)) model.info.push(metric("同一地点の室内外差", value(comparison.deltaC, " °C", 1),
            comparison.outsideObservedAt || ""))
        model.points = array(p.history).map(row => point(row, "temperatureC", "at"))
        model.gap = 3600000
        model.title = model.points.length === 1 ? "蓄積中" : "6時間の室温"
        if (caseId === "indoor-hourly") {
            model.title = "室温の観測履歴"
            model.rows = array(p.history).map(row => line(row.at, value(row.temperatureC, " °C", 1)))
        }
        model.unit = "°C"
    } else if (family === "air-quality" || family === "outdoor-conditions") {
        model.content = "metric"
        const current = object(object(p.weather).current), pollutants = object(p.pollutants)
        if (family === "air-quality") {
            const keys = ["aqi_us", "pm2_5", "pm10"]
            const labels = ["米国 AQI", "PM2.5", "PM10"]
            const selected = caseId.includes("-detail-") ? index : 0
            const field = keys[selected]
            model.gaugeValue = p.aqi_us
            model.label = labels[selected]
            model.unit = selected === 0 ? "US AQI" : "µg/m³"
            model.main = selected === 0 ? value(p.aqi_us, "", 0) : value(pollutants[field], " " + model.unit, 1)
            model.note = p.aqi_category || ""
            model.title = "モデル予報"
            model.points = array(p.hourly).map(row => point(Object.assign({forecast: true}, row), field))
            model.info = keys.slice(1).map((key, i) => metric(labels[i + 1], value(pollutants[key], " µg/m³", 1)))
        } else {
            const wbgt = object(p.wbgt), measured = object(wbgt.observed)
            model.label = "体感温度"
            model.main = value(current.apparentTemperatureC, " °C", 1)
            model.title = "時間別外出予報"
            model.unit = "°C"
            model.points = array(object(p.weather).hourly).map(row => point(Object.assign({forecast: true}, row), "apparentTemperatureC"))
            model.info = [metric("紫外線指数", value(current.uvIndex, "", 1)), metric("湿度", value(current.humidityPct, " %", 0)),
                          metric("実測 WBGT", value(measured.value, " °C", 1), measured.location)]
            if (caseId.includes("-detail-")) {
                const fields = ["apparentTemperatureC", "uvIndex", "value", "humidityPct"]
                const labels = ["体感温度", "紫外線指数", "WBGT", "相対湿度"]
                const units = ["°C", "", "°C", "%"]
                model.label = labels[index]
                model.unit = units[index]
                const isWbgt = index === 2
                const forecast = isWbgt ? array(wbgt.forecast) : array(object(p.weather).hourly)
                model.main = value(isWbgt ? measured.value : current[fields[index]],
                                   model.unit ? " " + model.unit : "", index === 3 ? 0 : 1)
                if (isWbgt) model.note = number(measured.value) ? "実測値" : "実測値は未取得"
                model.title = isWbgt ? "WBGT モデル予報" : labels[index] + "の時間別予報"
                model.points = forecast.map(row => point(Object.assign({forecast: true}, row), fields[index]))
            }
        }
    } else if (family === "markets" || family === "fuel-prices" || family === "cost-of-living" || family === "cost") {
        model.content = "metric"
        if (family === "markets") {
            const quotes = array(p.quotes).concat(array(p.favorites))
            const quote = object(quotes[Math.min(index < 0 ? 0 : index, quotes.length - 1)])
            model.label = quote.name || quote.ticker || quote.id || "銘柄"
            model.main = marketPrice(quote.price_e4)
            const market = object(["N225", "TOPX"].includes(quote.id) ? p.jp : p.us)
            model.note = [signedScaled(quote.change_bp, 100, 2, "%"), quote.day,
                          marketStatus(market.phase || quote.quality)].filter(Boolean).join("  ·  ")
            model.points = array(quote.series).map(row => point({d: row.d, price: number(row.c) ? row.c / 10000 : null}, "price", "d"))
            model.title = model.points.length ? "同一銘柄の価格履歴" : ""
            model.rows = quotes.map(row => Object.assign(line(row.name || row.ticker || row.id, marketPrice(row.price_e4),
                                                signedScaled(row.change_bp, 100, 2, "%")), {ticker: row.ticker}))
        } else if (family === "fuel-prices") {
            const regional = array(p.products)
            const national = array(object(p.national).products)
            const prefecture = object(p.prefecture)
            const history = array(p.history)
            const comparison = caseId === "fuel-prices-detail-2"
            const hasRegional = regional.some(row => number(row.value)) ||
                (!!prefecture.label && history.some(row => number(row.value)))
            const useNational = comparison || (!hasRegional && national.some(row => number(row.value)))
            const products = useNational && national.length ? national : regional
            const selected = products.find(row => row.product === p.comparisonProduct)
            const product = object(comparison ? selected :
                (selection >= 0 ? products[selection] : selected || products[0]))
            const nationalProduct = object(national.find(row => row.product === product.product))
            const unit = product.unit || ""
            const suffix = unit ? " " + unit : ""
            model.label = product.label || "燃料価格"
            model.main = value(product.value, suffix, 1)
            model.unit = unit
            model.note = [useNational && national.length ? "全国平均" : prefecture.label,
                          object(p.meta).periodEnd].filter(Boolean).join("  ·  ")
            model.points = !useNational && !!product.product && product.product === p.comparisonProduct
                ? history.map(row => point(row, "value", "periodEnd")) : []
            model.title = model.points.length ? "週次の価格推移" : ""
            model.rows = products.map(row => line(row.label, value(row.value, row.unit ? " " + row.unit : "", 1)))
            if (comparison) {
                model.main = value(nationalProduct.value, suffix, 1)
                model.rows = selected ? array(p.prefectureComparison).map(row => {
                    const difference = number(row.value) && number(nationalProduct.value)
                        ? Math.round((row.value - nationalProduct.value) * 10) / 10 : null
                    const detail = difference === null ? "" :
                        "全国差 " + (difference > 0 ? "+" : "") + difference.toFixed(1) + suffix
                    return line(row.label, value(row.value, suffix, 1), detail)
                }) : []
                model.title = model.rows.length ? "同じ調査週の地域別価格" : ""
                if (!model.rows.length) model.note = "都道府県別の比較データを取得できません"
            }
        } else if (family === "cost-of-living") {
            const cpi = object(p.cpi)
            const selectedPrice = object(p.selectedSeries)
            const cards = array(p.cards)
            const hasAmount = row => number(object(row).value) && typeof row.itemLabel === "string"
            const isLegacyCpi = row => row && (row.unit === "指数" || /CPI|消費者物価指数/i.test(row.itemLabel || ""))
            const prices = cards.filter(row => !isLegacyCpi(row))
            const legacyCpi = isLegacyCpi(selectedPrice.definition) ? selectedPrice : null
            const cpiSeries = array(cpi.series)
            const indexData = cpiSeries.length
                ? cpiSeries.map(definition => ({
                    definition,
                    history: cpi.selectedSeriesId && definition.seriesId === cpi.selectedSeriesId ? cpi.history : [],
                    cpi: true
                }))
                : legacyCpi ? [{definition: legacyCpi.definition, history: legacyCpi.history, cpi: true}] : []
            const priceData = prices.map(definition => {
                const current = selectedPrice.definition
                const series = array(p.seriesCatalog).find(entry => definition.seriesId
                    ? object(entry.definition).seriesId === definition.seriesId
                    : object(entry.definition).itemLabel === definition.itemLabel
                      && object(entry.definition).unit === definition.unit)
                const matches = current && (definition.seriesId ? current.seriesId === definition.seriesId :
                    current.itemLabel === definition.itemLabel && current.unit === definition.unit)
                return {definition, history: matches ? selectedPrice.history : object(series).history}
            })
            const defaultPrice = hasAmount(selectedPrice.definition) && !legacyCpi ? selectedPrice : null
            const defaultCpi = indexData.find(row => cpi.selectedSeriesId
                && row.definition.seriesId === cpi.selectedSeriesId) || indexData.find(row => hasAmount(row.definition))
            const retail = entry => /小売/.test(object(entry.definition).surveyMethod || "")
                                     && !/卸売/.test(object(entry.definition).surveyMethod || "")
            const priceList = caseId === "cost-of-living-detail-1"
            const retailHistory = caseId === "cost-of-living-detail-2"
            const cpiDetail = caseId === "cost-of-living-detail-3"
            const choices = cpiDetail ? indexData : retailHistory ? priceData.filter(retail) :
                priceList ? priceData : priceData.concat(indexData)
            const selected = object(selection >= 0 && choices[selection] ? choices[selection] :
                cpiDetail ? defaultCpi :
                retailHistory ? (defaultPrice && retail(defaultPrice) ? defaultPrice : choices[0]) :
                priceList ? defaultPrice || choices[0] : defaultPrice || defaultCpi || priceData[0])
            const definition = object(selected.definition)
            const metadata = object(definition.meta)
            const indexLabel = row => /CPI|消費者物価指数/i.test(row.itemLabel || "")
                ? row.itemLabel : "CPI " + row.itemLabel
            const geographyAndDate = row => [row.geographyLabel, row.periodEnd].filter(Boolean).join("  ·  ")
            const amount = row => value(row.value, row.unit ? " " + row.unit : "", 1)
            model.label = definition.itemLabel ? (selected.cpi ? indexLabel(definition) : definition.itemLabel) :
                cpiDetail ? "消費者物価指数" : retailHistory ? "小売価格履歴" : "調査品目"
            const indexBase = selected.cpi ? cpiIndexBase(definition) : ""
            model.indexBase = indexBase
            model.unit = indexBase ? "" : (definition.unit || "")
            model.main = indexBase ? value(definition.value, "", 1) : amount(definition)
            model.note = definition.itemLabel ? geographyAndDate(definition) :
                cpiDetail ? "CPI を取得できません" :
                retailHistory ? "小売価格の系列を取得できません" : "品目価格を取得できません"
            if (selected.cpi && number(definition.yearOverYearPct)) {
                const percent = definition.yearOverYearPct
                model.note += (model.note ? "  ·  " : "") + "前年同月比 " + (percent > 0 ? "+" : "") + formatted(percent, 1) + "%"
            }
            model.source = metadata.attribution || model.source
            if (metadata.status === "stale" && model.status === "ok") model.status = "stale"
            model.points = array(selected.history).map(row => point(row, "value", "periodEnd"))
            model.title = model.points.length ? (selected.cpi ? "消費者物価指数の推移" : "同一品目の価格推移") : ""
            model.rows = choices.map(entry => {
                const row = entry.definition
                const indexBase = entry.cpi ? cpiIndexBase(row) : ""
                return Object.assign(
                    line(entry.cpi ? indexLabel(row) : row.itemLabel,
                         indexBase ? value(row.value, "", 1) : amount(row), geographyAndDate(row)),
                    indexBase ? {indexBase} : {})
            })
        } else {
            model.label = "当日の推定費用"
            model.main = value(p.todayUsd, " USD", 2)
            model.unit = "USD"
            model.title = "日別の推定費用"
            model.pointDigits = 4
            model.points = array(p.days || p.recentDays || p.history).map(row => point(row, "usd", "date"))
            model.info = [metric("月累計推定", value(p.monthUsd, " USD", 2)),
                          metric("前日同時刻", value(object(p.sameCutoffYesterday).usd, " USD", 2)),
                          metric("7日平均同時刻", value(object(p.sameCutoff7d).usd, " USD", 2)),
                          metric("月末推定", value(object(p.monthProjection).usd, " USD", 2))]
            if (caseId === "cost-providers-detail") {
                model.content = "monitor"
                model.rows = array(p.providers).map(row => line(row.provider, value(row.usd, " USD", 2), value(row.calls, " 件", 0)))
            } else if (caseId === "cost-evaluation-detail") {
                model.content = "monitor"
                const evaluation = object(p.evaluationDetail)
                model.rows = [line("評価版", evaluation.judgeVersion, [evaluation.from, evaluation.to].filter(Boolean).join(" ～ ")),
                    line("評価済み記事", value(evaluation.evaluated, " 件", 0), value(evaluation.acceptedPct, " %", 1)),
                    line("記事あたり facts tokens", value(evaluation.factsTokensPerArticle, "", 1))]
            } else if (caseId === "cost-update-wait" || caseId === "cost-collecting") {
                model.content = caseId === "cost-collecting" ? "monitor" : "metric"
                model.note = caseId === "cost-collecting" ? "観測データを蓄積中" : "更新を待っています"
                model.rows = [line("処理待ち", value(object(p.operations).backlog, " 件", 0),
                    object(p.operations).lastSuccessAt || "")]
            } else if (caseId === "cost-observed") {
                model.note = "観測済みの推定費用"
                model.points = array(p.days).filter(row => row.source === "observation").map(row => point(row, "usd", "date"))
            }
        }
    } else if (family === "news") {
        model.content = "reading"
        const items = array(p.items)
        model.article = object(items[Math.min(index < 0 ? 0 : index, items.length - 1)])
        model.items = items
        // The wire contract numbers article parts from zero.
        const article = model.article
        const part = article.part
        const page = offset => article.id && article.revision && Number.isInteger(part) &&
            part + offset >= 0 && part + offset < article.parts
            ? "news-part:" + article.id + ":" + (part + offset) + ":" + article.revision : ""
        model.previousPage = page(-1)
        model.nextPage = page(1)
    } else if (family === "astronomy") {
        model.content = "astronomy"
        model.label = "月齢"
        model.main = value(p.moonAge, "", 1)
        model.moonAge = p.moonAge
        model.sunrise = p.sunrise
        model.sunset = p.sunset
    } else {
        if (family === "traffic") {
            const reports = array(p.items || p.incidents)
            const counts = object(p.counts)
            model.rows = reports.map(row => line(
                row.road_number || trafficKind(row.category), trafficKind(row.category),
                [row.from, row.to].filter(Boolean).join(" → ")))
            if (caseId !== "traffic-detail" && (number(counts.matched) || reports.length)) {
                model.overview = overview(
                    number(counts.matched) ? "監視対象の報告" : "一覧に掲載した報告",
                    number(counts.matched) ? counts.matched : reports.length, "件", [
                        metric("渋滞", value(number(counts.congestion) ? counts.congestion :
                            reports.filter(row => row.category === "congestion").length, " 件")),
                        metric("事故", value(number(counts.accident) ? counts.accident :
                            reports.filter(row => row.category === "accident").length, " 件")),
                        metric("通行止め", value(number(counts.road_closed) ? counts.road_closed :
                            reports.filter(row => row.category === "road_closed").length, " 件"))
                    ],
                    number(counts.matched) && !p.truncated ? (p.area_name || "") : "掲載分の内訳")
            }
        } else if (family === "transit") {
            const nationwide = object(p.nationwide), region = object(p.region)
            const events = array(nationwide.events)
            const regional = caseId === "transit-detail-2"
            const favorites = caseId === "transit-detail-3"
            const rows = regional ? array(region.routes) : favorites ? array(p.favoriteRoutes) : events
            model.rows = rows.map(row => {
                const event = object(regional || favorites ? row.event : row)
                const status = event.kind ? railState(event.kind) : dataState(row.status)
                return Object.assign(line(row.routeName || row.operatorName, status,
                            [event.section, event.summary || event.message].filter(Boolean).join(" · ")),
                            {tone: ["suspended", "cancelled"].includes(event.kind) ? "alert" :
                                ["delay", "partial_service"].includes(event.kind) ? "warning" : ""})
            })
            model.note = regional ? region.label || "" : ""
            if (!caseId.includes("-detail") && nationwide.events !== undefined && nationwide.events !== null) {
                model.overview = overview("全国の掲載運行情報", events.length, "件", [
                    metric("運転見合わせ", value(events.filter(row => row.kind === "suspended").length, " 件")),
                    metric("遅延", value(events.filter(row => row.kind === "delay").length, " 件")),
                    metric("運行情報を取得した都道府県", value(nationwide.coverage ?
                        array(nationwide.coverage).filter(row => row.liveFresh > 0).length : null, " 件"))
                ], "提供元から取得できた掲載分")
            }
        } else if (family === "infra") {
            if (caseId.startsWith("infra-event-detail")) {
                const event = object(p.event)
                model.note = event.title || ""
                model.rows = array(p.updates).map(row => line(row.at, infraState(event.severity), row.text))
            } else {
                const collection = array(p.services || p.regions || p.incidents || p.events)
                model.rows = collection.map(row => Object.assign(line(row.name || row.brand || row.label || row.title,
                    infraState(row.severity || row.status), row.scope || row.reason || dataState(row.quality)),
                    {eventId: row.eventId || (p.events || p.incidents ? row.id : ""), tone: statusTone(row.severity || row.status)}))
                if (caseId === "infra-incident") model.rows = model.rows.filter(row => row.value !== infraState("operational"))
                if (caseId === "infra-loading-detail") model.status = scene.status || "loading"
                if ((caseId === "infra" || caseId === "infra-incident") && collection.length) {
                    const severities = collection.map(row => row.severity || row.status)
                    const impaired = severities.filter(state => ["major_outage", "partial_outage", "outage", "degraded"].includes(state)).length
                    const unknown = severities.filter(state => !state || state === "unknown" || state === "unavailable").length
                    model.overview = overview("掲載サービスの障害・性能低下", impaired, "件", [
                        metric("重大障害", value(severities.filter(state => state === "major_outage").length, " 件")),
                        metric("一部障害・性能低下", value(severities.filter(state => ["partial_outage", "outage", "degraded"].includes(state)).length, " 件")),
                        metric("未確認", value(unknown, " 件"))
                    ], "掲載対象 " + collection.length + " 件")
                }
            }
        } else {
            const monitored = array(p.services || p.incidents || p.events)
            model.rows = monitored.map(row => Object.assign(line(row.name || row.label || row.title,
                infraState(row.severity || row.status || row.state), row.reason || dataState(row.reasonCode) || row.summary),
                {tone: statusTone(row.severity || row.status || row.state)}))
            if (family === "my-infra" && p.total === 0 && !monitored.length) {
                model.emptyTitle = "監視対象のサービスがありません"
            } else if (family === "my-infra" && !caseId.includes("-detail") && (number(p.total) || monitored.length)) {
                const impairments = monitored.filter(row => ["outage", "degraded"].includes(row.state)).length
                const unknown = monitored.filter(row => row.state === "unknown").length
                model.overview = overview(number(p.attention) ? "要確認と報告されたサービス" : "掲載サービスの障害・性能低下",
                    number(p.attention) ? p.attention : impairments, "件", [
                        metric("対象サービス", value(number(p.total) ? p.total : monitored.length, " 件")),
                        metric("未確認", value(number(p.unknown) ? p.unknown : unknown, " 件"))
                    ])
            }
        }
        if (model.rows.length && (selection >= 0 || (caseId.includes("-detail") && !caseId.startsWith("infra-"))))
            model.selectedRow = model.rows[Math.max(0, selection)] || model.rows[0]
    }
    return model
}

function earthCategory(category) {
    return ({wildfires:"火災", volcanoes:"火山", severeStorms:"暴風雨", floods:"洪水",
             seaLakeIce:"海氷・湖氷", drought:"干ばつ", earthquakes:"地震"})[category] || category || "分類不明"
}

function infraState(status) {
    return ({operational:"稼働中", ok:"稼働中", degraded:"性能低下", partial_outage:"一部障害",
             major_outage:"重大障害", outage:"障害", unknown:"未確認", excluded:"監視対象外"})[status] || status || "未確認"
}

function eventTime(seconds) {
    return number(seconds) && seconds > 0 ? new Date(seconds * 1000).toISOString() : ""
}

function countryMarkers(codes) {
    return Array.from(new Set(codes)).filter(code => Object.prototype.hasOwnProperty.call(countryPositions, code))
        .map(code => Object.assign({code}, countryPositions[code]))
}

function publicationTime(value) {
    return typeof value === "string" ? value : eventTime(value)
}

function overview(label, count, unit, metrics, scope) {
    return {label, count: String(count), unit, metrics, scope: scope || ""}
}

function trafficKind(code) {
    return ({accident:"事故", congestion:"渋滞", roadworks:"道路工事", lane_closed:"車線規制",
             road_closed:"通行止め", other:"その他", unknown:"分類未確認"})[code] || "分類未確認"
}

function railState(code) {
    return ({delay:"遅延", suspended:"運転見合わせ", cancelled:"運休", partial_service:"一部運転",
             resumed:"運転再開", other:"その他の運行情報"})[code] || "状況未確認"
}

function dataState(code) {
    return ({ok:"取得済み", fresh:"取得済み", partial:"一部取得", stale:"期限切れ",
             expired:"期限切れ", unavailable:"未取得", unknown:"未確認", disabled:"無効",
             latency:"応答遅延", not_reported:"報告なし"})[code] || ""
}

function statusTone(code) {
    if (code === "major_outage" || code === "outage") return "alert"
    if (code === "partial_outage" || code === "degraded") return "warning"
    return ""
}

function linkTitle(id, fallback) {
    return ({
        "news-long": "長文記事", "news-long-last": "長文記事 · 最終ページ",
        "news-multipart": "分割された記事", "journey-map-detail": "移動経路の地図",
        "settings-11": "巡回順序", "infra-services-detail-page2": "サービス一覧 · 次ページ",
        "infra-aws-detail-page2": "AWS リージョン · 次ページ", "infra-event-detail-page2": "障害情報 · 次ページ",
        "space-weather-aurora-south": "オーロラ予報 · 南半球"
    })[id] || fallback
}
