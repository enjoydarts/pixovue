import QtQml

QtObject {
    id: history

    property var snapshot: ({})
    property bool connected: false
    property var samples: []
    property var slotKeys: []
    property string identity: ""
    property double latestObservedMs: -1

    function clear() {
        samples = []
        slotKeys = []
        identity = ""
        latestObservedMs = -1
    }

    function identityFor(indoor, payload) {
        const fields = ["siteId", "locationId", "sensorId", "deviceId", "roomId", "location"]
        const parts = [indoor.source || "", (snapshot.settings || {}).indoorSiteId || ""]
        for (const object of [indoor, payload]) {
            for (const field of fields) {
                const value = object[field]
                parts.push(value === undefined || value === null ? null : value)
            }
        }
        return JSON.stringify(parts)
    }

    function consume() {
        if (!connected) {
            clear()
            return
        }

        // A snapshot without indoor data is normal while another scene is selected.
        const indoor = snapshot ? snapshot.indoor : null
        if (!indoor)
            return

        const status = indoor.status || ""
        if (["authentication", "unauthorized", "disabled"].includes(status) || indoor.reasonCode === "authentication") {
            clear()
            return
        }
        if (status === "expired")
            return
        if (status !== "ok" && status !== "partial" && status !== "stale")
            return

        const payload = indoor.payload || ({})
        const nextIdentity = identityFor(indoor, payload)
        if (identity && identity !== nextIdentity)
            clear()
        identity = nextIdentity

        const at = Date.parse(indoor.observedAt || "")
        const humidity = payload.humidityPct
        const now = Date.parse((snapshot.clock || {}).utc || "")
        if (!Number.isFinite(at) || at > now + 60000 || at < latestObservedMs ||
                !(humidity === null || (typeof humidity === "number" && Number.isFinite(humidity) &&
                                        humidity >= 0 && humidity <= 100)))
            return

        const slot = Math.floor(at / 900000)
        const next = samples.slice()
        const keys = slotKeys.slice()
        const existing = keys.indexOf(slot)
        if (existing >= 0) {
            if (at <= Date.parse(next[existing].at))
                return
            next[existing] = {at: new Date(at).toISOString(), humidityPct: humidity}
        } else {
            keys.push(slot)
            next.push({at: new Date(at).toISOString(), humidityPct: humidity})
        }

        const firstSlot = slot - 23
        const keptSamples = []
        const keptKeys = []
        for (let i = 0; i < keys.length; ++i) {
            if (keys[i] >= firstSlot && keys[i] <= slot) {
                keptKeys.push(keys[i])
                keptSamples.push(next[i])
            }
        }
        samples = keptSamples
        slotKeys = keptKeys
        latestObservedMs = at
    }

    onSnapshotChanged: consume()
    onConnectedChanged: consume()
    Component.onCompleted: consume()
}
