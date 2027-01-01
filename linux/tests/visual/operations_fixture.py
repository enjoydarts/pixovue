"""Synthetic OS/IPC values used only by the offscreen capture driver."""

def supports(case):
    return case.startswith(("linux-", "diagnostic-", "startup-", "settings-wifi-", "settings-ota-", "status-")) or case in {
        "settings-7", "settings-12", "settings-15", "settings-cellular-status", "cellular-status-home"
    }


def apply(case, state):
    if case.startswith(("tsunami-", "earthquake-", "eew-")) or case == "theme-auto-alert":
        wave = case.startswith("tsunami-")
        forecast = case == "eew-forecast"
        second = case == "earthquake-next"
        active = state["disasters"]["active"]
        active.update(kind="tsunami" if wave else "eew", eventKey="training/02" if second else "training/01",
                      title="津波警報" if wave else "緊急地震速報（予報）" if forecast else "緊急地震速報（警報）",
                      intensity="4" if forecast else "6弱" if second else "5弱", revision=2 if second else 1,
                      receivedAt="06:49:01 JST" if case == "theme-auto-alert" else "21:59:20 JST" if second else "21:58:09 JST",
                      reportedAt="06:49:00 JST" if case == "theme-auto-alert" else "21:59:19 JST" if second else "21:58:08 JST",
                      area="訓練地域 B" if second else "訓練地域 A", hypocenter="訓練沖 B" if second else "訓練沖 A")
        if not wave:
            active.update(category="eew-forecast" if forecast else "eew-warning", muted=case == "earthquake-muted")
        if case == "earthquake-cancel":
            state["disasters"]["notice"] = dict(active, cancelled=True, title="緊急地震速報（取消）",
                                                 reportedAt="21:58:24 JST", receivedAt="21:58:25 JST")
        if second:
            active.update(latitude=33.2, longitude=134.9)
        if not wave:
            other = dict(active, eventKey="training/03", intensity="5強", hypocenter="訓練沖 C",
                         latitude=34.0, longitude=135.2, muted=False)
            state["disasters"]["events"] = [active, other]
            if second:
                state["disasters"]["active"] = other
    if case.startswith("tsunami-"):
        active.pop("message", None)
        active.update(eventKey="tsunami/training")
        areas = [dict(name="訓練沿岸 A", eventId="training", code="210", kind="津波警報", kindCode="52", wave="3 m", arrival="22:20"),
                 dict(name="訓練沿岸 B", eventId="training", code="220", kind="津波注意報", kindCode="51", wave="1 m", arrival="22:36")]
        state["disasters"]["tsunami"] = dict(coverage="partial" if case == "tsunami-partial" else "complete", current=areas)
        state["tsunami-history"] = dict(status="ok",payload=dict(coverage="complete",
            items=[dict(reportedAt="21:48", areaCount=2, areas=areas)]))
    elif case.startswith(("earthquake-", "eew-")) or case == "theme-auto-alert":
        active.setdefault("latitude",38.4)
        active.setdefault("longitude",142.5)
    elif case.startswith("quake"):
        state["quake-history"] = dict(status="ok", payload=dict(coverage="complete", items=[
            dict(hypocenter="訓練震源 A", maxIntensity="4", reportedAt="21:51", magnitude=5.2, latitude=38.4, longitude=142.5),
            dict(hypocenter="訓練震源 B", maxIntensity="2", reportedAt="20:38", magnitude=3.6)]))
    elif case in ("weather-alert", "weather-map"):
        state["weather-alert"] = dict(status="ok", payload=dict(coverage="complete",
            alerts=[dict(name="大雨警報", targetCode="1310300", targetName="訓練地域", issuedAt="21:55")]))
    elif case.startswith("typhoon"):
        state["typhoon"] = dict(status="ok", payload=dict(coverage="complete", storms=[dict(
            name="台風（訓練）", reportedAt="21:00", classification="訓練用の予報",
            points=[dict(latitude=30, longitude=134, pressureHpa=980, label="実況"), dict(latitude=32, longitude=135, label="予報"),
                    dict(latitude=34, longitude=136.5, label="予報")])]))
    if not supports(case):
        return
    core = state["core"]
    core.update(fixtureMode=True, commit="fixture", networkState="online", database="ready")
    if case in {"linux-auth", "startup-initial"}:
        core["networkState"] = "unconfigured"
    if case in {"settings-wifi-no-networks", "linux-degraded"}:
        core["networkState"] = "offline"
    if case in {"settings-wifi-connecting", "startup-saved"}:
        core["networkState"] = "connecting"
    if case == "linux-degraded":
        core.update(ready=False, alertConnected=False, database="unconfirmed")
    if case == "startup-time":
        state["clock"]["ntpSynced"] = False
    if case == "linux-audio":
        state["audio"]["available"] = False
    state["disasters"].update(connection="receiving", eewGap=case == "linux-recovery",
                              ledgerHealthy=True, tsunami={"coverage": "partial" if case == "linux-recovery" else "complete"})
    core["updatePhase"] = {"settings-ota-install":"installing", "settings-ota-verify":"verifying",
                           "linux-update-failed":"failed", "settings-ota-rollback":"rollback"}.get(case, "idle")
    core["power"] = {"status-charging":"充電中", "status-capped":"充電制限中"}.get(case, "")
    state["audio"]["testConfigured"] = case == "linux-audio-test"
