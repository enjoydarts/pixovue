#include "Operations.hpp"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTimer>

Operations::Operations(bool enabled) : enabled_(enabled)
{
    connect(&process_, &QProcess::errorOccurred, this, [this] {
        result_ = "管理コマンドを実行できませんでした";
        emit changed();
    });
    connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (code != 0 || status != QProcess::NormalExit) {
            result_ = "処理に失敗しました。接続と権限を確認してください";
        } else if (action_ == "doctor") {
            const auto doc = QJsonDocument::fromJson(process_.readAllStandardOutput());
            facts_ = doc.object().toVariantMap();
            result_ = facts_.isEmpty() ? "診断結果を取得できません" : "診断結果を更新しました";
        } else if (action_ == "export") {
            result_ = "保存しました　" + file_;
        } else if (action_ == "test") {
            result_ = "テスト音の再生処理が完了しました";
        } else {
            result_ = "管理操作を実行しました";
        }
        emit changed();
    });
}

void Operations::run(const QString &action)
{
    if (!enabled_ || busy()) return;
    const auto folder = QCoreApplication::applicationDirPath();
    QString binary = folder + "/pixovuectl";
    QStringList args;
    if (action == "doctor") {
        args = {"doctor", "--json"};
    } else if (action == "maintenance") {
        args = {"maintenance", "on"};
    } else if (action == "test") {
        binary = folder + "/pixovue-alert";
        args = {"--test-audio"};
    } else if (action == "export") {
        auto path = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        if (path.isEmpty() || !QDir(path).exists()) path = QDir::homePath();
        file_ = path + "/pixovue-diagnostics-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss") + ".json";
        args = {"diagnostics", "export", file_};
    } else return;
    action_ = action;
    result_.clear();
    process_.start(binary, args);
    emit changed();
}
