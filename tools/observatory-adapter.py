"""Adapt the legacy App-only landscape methods for the host preview.

The app owns these routines on both sides of the comparison. Compile the actual
drawing statements from each checkout with the same synthetic, in-memory inputs.
No firmware or network state is initialized.
"""
from pathlib import Path
import sys

source = Path(sys.argv[1]) / "firmware/pixovue/PixovueApp.hpp"
app = source.read_text()
out = Path(sys.argv[2])
tools = Path(__file__).resolve().parent


def section(code, start, end):
    i = code.index(start)
    return code[i:code.index(end, i)]


def method(name, following):
    code = section(app, "  void " + name + "(", "  void " + following + "(")
    return code[code.index("{")+1:code.rindex("}")]


# Reuse the real fixture definitions, including rare states, without copying
# a second set of JSON or substituting mock artwork.
scenes = (tools / "portrait-scenes-preview.hpp").read_text()
classic = section(scenes, "  auto classic=classicData();", "  auto earth=")
classic = classic.replace("portrait::classic(", "showClassic(")
classic = classic.replace("auto classic=classicData();", "auto classic=classicData(); classic.theme=Theme::Dark;")
classic = classic.replace("expired.nowEpoch=0;", "expired.nowEpoch=0;expired.trusted=false;")
classic = "\n".join(line for line in classic.splitlines() if "  landscape(" not in line)
(out / "classic-cases.inc").write_text(classic)

alerts = (tools / "rotation-preview.hpp").read_text()
alerts = section(alerts, "  auto stamp=[]", "\n}")
alerts = alerts.replace("portrait::classic(", "showClassic(")
alerts = alerts.replace("pd::", "demo::")
alerts = alerts.replace("notice.canceled=true;", """
#ifdef PIXOVUE_OBSERVATORY_AFTER
  notice.muted=true;
#endif
  save("earthquake-muted",[&](Canvas& c){demo::eewDetail(c,notice,true,false,"12/20 13:41",false);});
#ifdef PIXOVUE_OBSERVATORY_AFTER
  notice.muted=false;
#endif
  std::strcpy(notice.hypocenter,"別の訓練用震央");
#ifdef PIXOVUE_OBSERVATORY_AFTER
  notice.serial=1;std::strcpy(notice.receivedTime,"13:44");
#endif
  save("earthquake-next",[&](Canvas& c){demo::eewDetail(c,notice,true,false,"12/20 13:44",false);});
  notice.canceled=true;notice.activeCount=0;""")
alerts = alerts.replace("notice.target=", """
#ifdef PIXOVUE_OBSERVATORY_AFTER
  notice.training=true;notice.serial=3;
  std::strcpy(notice.receivedTime,"13:41");
#endif
  notice.target=""")
alerts = alerts.replace('  save("tsunami-areas"', """
  save("tsunami-partial",[&](Canvas& c){demo::tsunami(c,&selected,counts,coasts,view,&local,true,true,true,
    stamp,disaster_render::BulletinCoverage::Partial);});
  save("tsunami-areas" """.rstrip())
(out / "alert-cases.inc").write_text(alerts)
for name, following in [("drawHistoryList","drawQuakeMap"),("drawTsunamiHistory","drawWeatherMap"),
                        ("drawTsunamiAreas","drawDisasterOther"),("drawWeatherMap","drawTyphoonMap")]:
    code = method(name, following)
    code = code.replace("[this]", "[&]").replace("disasterNavigation(c);", "disaster_render::navigation(c, tab);")
    code = code.replace("shownHistoryPage_.get()", "shownHistoryPage_").replace("shownTsunamiHistory_.get()", "shownTsunamiHistory_")
    code = code.replace("marketTimestamp(", "fixtureTimestamp(")
    (out / (name + ".inc")).write_text(code)
fresh_line = next(line for line in app.splitlines() if line.startswith("      if(!fresh)c.text(")
                  and "最新状況未確認" in line)
typhoon = section(app, fresh_line, '    }\n    c.text(70,710')
(out / 'typhoon.inc').write_text(typhoon)

if "ObservatoryUpdate.hpp" not in app:
    ota = method("drawOtaInstallScreen", "drawProfile")
    draw = section(ota, "      home::background(canvas", "    if (!(first ? submitFrame()")
    draw = draw.replace("progress.stage == ota::Stage::Downloading", "downloading")
    draw = draw.replace("otaStageText(progress.stage)", '"イメージを検証中"')
    draw = draw.replace("offer.version", '"2.16.0"')
    (out / "ota-legacy.inc").write_text(section(ota, "    const auto bg =", "    DisplayCanvas") + "{\n" + draw)
