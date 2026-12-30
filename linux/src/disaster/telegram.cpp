#include "telegram.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <zlib.h>

namespace pixovue::disaster {
namespace {

const QString rootNs = "http://xml.kishou.go.jp/jmaxml1/";
const QString headNs = rootNs + "informationBasis1/";
const QString bodyNs = rootNs + "body/seismology1/";
const QString basisNs = rootNs + "elementBasis1/";
const QSet<QString> classifications{"eew.warning", "eew.forecast", "telegram.earthquake"};
const QSet<QString> types{"VXSE43", "VXSE45", "VXSE51", "VXSE52", "VXSE53", "VXSE61",
                          "VTSE41", "VTSE51", "VTSE52"};
constexpr int MaxXml = 2 * 1024 * 1024;

bool sameSet(const QJsonValue& value, const QSet<QString>& expected)
{
    const auto array = value.toArray();
    QSet<QString> actual;
    for (const auto& item : array)
        actual.insert(item.toString());
    return actual == expected && array.size() == expected.size();
}

bool digits(const QString& value, int length)
{
    static const QRegularExpression pattern("^[0-9]+$");
    return value.size() == length && pattern.match(value).hasMatch();
}

QByteArray unzip(const QByteArray& bytes)
{
    QByteArray output(MaxXml + 1, Qt::Uninitialized);
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(bytes.constData()));
    stream.avail_in = static_cast<uInt>(bytes.size());
    stream.next_out = reinterpret_cast<Bytef*>(output.data());
    stream.avail_out = static_cast<uInt>(output.size());
    if (inflateInit2(&stream, MAX_WBITS + 16) != Z_OK)
        return {};
    const auto result = inflate(&stream, Z_FINISH);
    inflateEnd(&stream);
    if (result != Z_STREAM_END || stream.avail_in || stream.total_out > MaxXml)
        return {};
    output.resize(static_cast<qsizetype>(stream.total_out));
    return output;
}

struct Node {
    QString name;
    QString ns;
    QString text;
    QString type;
    QString description;
    QString condition;
    QList<Node> children;

    const Node& child(const QString& wanted) const
    {
        for (const auto& row : children)
            if (row.name == wanted && row.ns == ns)
                return row;
        static const Node empty;
        return empty;
    }
};

bool readNode(QXmlStreamReader& xml, Node& node, int depth, int& count)
{
    if (depth > 32 || ++count > 12000)
        return false;
    node.name = xml.name().toString();
    node.ns = xml.namespaceUri().toString();
    node.type = xml.attributes().value("type").toString();
    node.description = xml.attributes().value("description").toString();
    node.condition = xml.attributes().value("condition").toString();
    while (!xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::StartElement: {
            Node child;
            if (!readNode(xml, child, depth + 1, count))
                return false;
            node.children.push_back(std::move(child));
            break;
        }
        case QXmlStreamReader::Characters:
            if (node.text.size() + xml.text().size() > 4096)
                return false;
            node.text += xml.text();
            break;
        case QXmlStreamReader::EndElement:
            return true;
        case QXmlStreamReader::DTD:
        case QXmlStreamReader::EntityReference:
            return false;
        default:
            break;
        }
    }
    return false;
}

QJsonObject earthquakeCoordinates(const Node& hypocenterArea)
{
    static const QRegularExpression coordinatePattern(
        "^([+-][0-9]{1,2}(?:\\.[0-9]+)?)([+-][0-9]{1,3}(?:\\.[0-9]+)?)(?:[+-][0-9]{1,8}(?:\\.[0-9]+)?)?/$");
    QJsonObject coordinates;
    for (const auto& node : hypocenterArea.children) {
        if (node.name != "Coordinate" || node.ns != basisNs || !node.condition.isEmpty())
            continue;
        const auto match = coordinatePattern.match(node.text);
        if (!match.hasMatch())
            continue;
        bool validLatitude = false;
        bool validLongitude = false;
        const double latitude = match.captured(1).toDouble(&validLatitude);
        const double longitude = match.captured(2).toDouble(&validLongitude);
        if (!validLatitude || !validLongitude || latitude < -90 || latitude > 90 ||
            longitude < -180 || longitude > 180)
            continue;
        const QJsonObject point{{"latitude", latitude}, {"longitude", longitude}};
        if (!coordinates.isEmpty() && coordinates != point)
            return {};
        coordinates = point;
    }
    return coordinates;
}

void fillEew(Telegram& telegram, const Node& control, const Node& head, const Node& body,
             const QSet<QString>& codes)
{
    const bool warning = telegram.type == "VXSE43";
    const QString title = warning ? "緊急地震速報（警報）" : "緊急地震速報（地震動予報）";
    const auto serial = head.child("Serial").text;
    if (!digits(telegram.id, 14) || serial.size() > 9 || !digits(serial, serial.size()) ||
        serial.toUInt() == 0 || title != control.child("Title").text ||
        title != head.child("Title").text || head.child("InfoKind").text != "緊急地震速報")
        return;

    auto& update = telegram.eew;
    update.eventId = telegram.id.toStdString();
    update.kind = warning ? eew::Kind::Warning : eew::Kind::Forecast;
    update.serial = serial.toUInt();
    update.reportEpoch = telegram.reported.toSecsSinceEpoch();
    update.cancel = telegram.cancelled;
    update.correction = head.child("InfoType").text == "訂正";
    update.final = body.child("NextAdvisory").text.contains("最終報");
    update.reliable = false;
    const auto& earthquake = body.child("Earthquake");
    if (earthquake.child("Condition").text != "仮定震源要素") {
        const auto& area = earthquake.child("Hypocenter").child("Area");
        update.hypocenter = area.child("Name").text.left(120).toStdString();
        telegram.seismic = earthquakeCoordinates(area);
    }

    if (warning) {
        QSet<QString> targets;
        bool valid = false;
        for (const auto& information : head.child("Headline").children) {
            if (information.name != "Information" || information.ns != headNs ||
                information.type != "緊急地震速報（細分区域）")
                continue;
            valid = true;
            for (const auto& item : information.children) {
                if (item.name != "Item" || item.ns != headNs)
                    continue;
                if (item.child("Kind").child("Code").text != "31")
                    return;
                for (const auto& area : item.child("Areas").children) {
                    const auto code = area.child("Code").text;
                    if (area.name != "Area" || area.ns != headNs)
                        continue;
                    if (!digits(code, 3) || targets.size() >= 200) {
                        update = {};
                        return;
                    }
                    targets.insert(code);
                }
            }
        }
        if (valid && !targets.isEmpty() && !codes.isEmpty())
            update.target = codes.intersects(targets) ? eew::Target::In : eew::Target::Out;
        return;
    }

    int highest = -1;
    int count = 0;
    for (const auto& pref : body.child("Intensity").child("Forecast").children) {
        if (pref.name != "Pref" || pref.ns != bodyNs)
            continue;
        for (const auto& area : pref.children) {
            if (area.name != "Area" || area.ns != bodyNs)
                continue;
            const auto code = area.child("Code").text;
            if (++count > 200 || !digits(code, 3)) {
                update = {};
                return;
            }
            if (!codes.isEmpty() && update.target == eew::Target::Unknown)
                update.target = eew::Target::Out;
            if (!codes.contains(code))
                continue;
            update.target = eew::Target::In;
            const auto& intensity = area.child("ForecastInt");
            const auto from = intensity.child("From").text.toStdString();
            const auto to = intensity.child("To").text.toStdString();
            const int rank = eew::intensityRank(from);
            if (rank > highest) {
                highest = rank;
                update.forecastIntensity = from;
            }
            update.reliable |= rank >= 0 && eew::intensityRank(to) >= rank;
        }
    }
}

QJsonArray tsunamiAreas(const Node& tsunami, bool authoritative, bool& partial)
{
    QJsonArray rows;
    QSet<QString> seen;
    for (const auto& item : tsunami.child(authoritative ? "Forecast" : "Observation").children) {
        if (item.name != "Item" || item.ns != bodyNs)
            continue;
        const auto& area = item.child("Area");
        const auto code = area.child("Code").text;
        const auto name = area.child("Name").text;
        const auto& kind = item.child("Category").child("Kind");
        const auto kindCode = kind.child("Code").text;
        if (!validTsunamiCode(code) || (authoritative && tsunamiSeverity(kindCode) < 0) ||
            name.isEmpty() || seen.contains(code) || rows.size() >= 128) {
            partial = true;
            continue;
        }
        seen.insert(code);
        QJsonObject row{{"code", code}, {"name", name.left(95)}};
        if (authoritative) {
            row["kind"] = kind.child("Name").text.left(95);
            row["kindCode"] = kindCode;
            const auto& firstHeight = item.child("FirstHeight");
            auto arrival = firstHeight.child("ArrivalTime").text;
            if (arrival.isEmpty())
                arrival = firstHeight.child("Condition").text;
            row["arrival"] = arrival.left(63);
        }
        const auto& station = item.child("Station");
        const auto& heightParent = authoritative ? item.child("MaxHeight") : station.child("MaxHeight");
        QString wave;
        for (const auto& height : heightParent.children)
            if (height.name == "TsunamiHeight" && height.ns == basisNs)
                wave = height.description.isEmpty() ? height.text : height.description;
        if (authoritative)
            row["wave"] = wave.left(63);
        else if (!station.child("Name").text.isEmpty() && !wave.isEmpty())
            row["observations"] = QJsonArray{QJsonObject{{"name", station.child("Name").text.left(63)},
                {"time", heightParent.child("DateTime").text.left(31)}, {"wave", wave.left(31)}}};
        rows.append(row);
    }
    return rows;
}

} // namespace

QDateTime utcStamp(const QJsonValue& value)
{
    const QString stamp = value.toString();
    static const QRegularExpression pattern("^\\d{4}-\\d{2}-\\d{2}T\\d{2}:\\d{2}:\\d{2}(?:\\.\\d{1,3})?(?:Z|\\+09:00)$");
    if (!pattern.match(stamp).hasMatch())
        return {};
    return QDateTime::fromString(stamp, Qt::ISODateWithMs).toUTC();
}

QJsonArray Telegram::areas() const
{
    return seismic.value("areas").toArray();
}

bool validSubscription(const QJsonObject& object)
{
    return sameSet(object["classifications"], classifications) && sameSet(object["types"], types);
}

bool decodeWireTelegram(const QJsonObject& data, QByteArray& xml, QString& type, QString& id)
{
    const auto head = data["head"].toObject();
    type = head["type"].toString();
    id = data["id"].toString();
    if (!head["test"].isBool() || head["test"].toBool() || data["format"].toString() != "xml" ||
        id.isEmpty() || id.size() > 128 || !types.contains(type))
        return false;
    const auto classification = data["classification"].toString();
    const QString expected = type == "VXSE43" ? "eew.warning" :
        type == "VXSE45" ? "eew.forecast" : "telegram.earthquake";
    if (classification != expected || !data.contains("compression"))
        return false;

    xml.clear();
    const auto body = data["body"].toString().toUtf8();
    const auto encoding = data["encoding"].toString();
    const auto compression = data["compression"];
    if (encoding == "utf-8" && compression.isNull())
        xml = body;
    else if (encoding == "base64") {
        const auto decoded = QByteArray::fromBase64Encoding(body, QByteArray::AbortOnBase64DecodingErrors);
        if (!decoded)
            return false;
        if (compression.isNull())
            xml = decoded.decoded;
        else if (compression.toString() == "gzip")
            xml = unzip(decoded.decoded);
    }
    return !xml.isEmpty() && xml.size() <= MaxXml;
}

Telegram parseTelegram(const QByteArray& content, const QString& type, const QString& telegramId,
                       const QSet<QString>& eewCodes, QDateTime now)
{
    const bool isEew = type == "VXSE43" || type == "VXSE45";
    if (!types.contains(type) || content.isEmpty() || content.size() > (isEew ? 256 * 1024 : MaxXml))
        return {};
    QXmlStreamReader xml(content);
    while (!xml.atEnd() && xml.readNext() != QXmlStreamReader::StartElement)
        if (xml.isDTD() || xml.isEntityReference())
            return {};
    Node report;
    int count = 0;
    if (!readNode(xml, report, 0, count) || report.name != "Report" || report.ns != rootNs)
        return {};
    while (!xml.atEnd())
        xml.readNext();
    if (xml.hasError())
        return {};

    const auto& control = report.child("Control");
    const Node* head = nullptr;
    const Node* body = nullptr;
    for (const auto& child : report.children) {
        if (child.name == "Head" && child.ns == headNs) {
            if (head)
                return {};
            head = &child;
        }
        if (child.name == "Body" && child.ns == bodyNs) {
            if (body)
                return {};
            body = &child;
        }
    }
    if (!head || !body || control.child("Status").text != "通常")
        return {};
    const QString kind = head->child("InfoType").text;
    const auto published = utcStamp(head->child("ReportDateTime").text);
    const QString id = head->child("EventID").text;
    static const QRegularExpression validEvent("^[A-Za-z0-9_-]{1,31}$");
    if (!published.isValid() || published > now || !validEvent.match(id).hasMatch() ||
        (kind != "発表" && kind != "訂正" && kind != "取消"))
        return {};
    Telegram telegram{type, id, published, kind == "取消", false, {}, {}};
    if (isEew) {
        fillEew(telegram, control, *head, *body, eewCodes);
        if (telegram.eew.eventId.empty())
            return {};
        telegram.eew.telegramId = telegramId.toStdString();
    } else if (type.startsWith("VTSE")) {
        telegram.seismic["areas"] = tsunamiAreas(body->child("Tsunami"), type == "VTSE41", telegram.partial);
    } else {
        const auto& earthquake = body->child("Earthquake");
        telegram.seismic = {{"id", id}, {"type", type}, {"cancel", telegram.cancelled},
            {"reportedAt", published.toString(Qt::ISODateWithMs)},
            {"occurredAt", earthquake.child("OriginTime").text.left(31)},
            {"hypocenter", earthquake.child("Hypocenter").child("Area").child("Name").text.left(95)},
            {"maxIntensity", body->child("Intensity").child("Observation").child("MaxInt").text.left(11)}};
    }
    return telegram;
}

bool validTsunamiCode(const QString& code)
{
    static const QSet<QString> official{"100","101","102","110","111","120","200","201","202","210",
        "220","230","240","250","300","310","311","312","320","321","330","340","341","350","360",
        "361","370","380","390","391","400","500","510","520","521","522","530","540","550","551",
        "560","570","580","590","600","601","610","700","701","710","711","712","720","730","731",
        "740","750","751","760","770","771","772","773","800","801","802"};
    return official.contains(code);
}

int tsunamiSeverity(const QString& kindCode)
{
    if (kindCode == "52" || kindCode == "53")
        return 3;
    if (kindCode == "51")
        return 2;
    if (kindCode == "62")
        return 1;
    static const QSet<QString> inactive{"00","50","60","71"};
    return inactive.contains(kindCode) ? 0 : -1;
}

} // namespace pixovue::disaster
