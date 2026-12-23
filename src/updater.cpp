#include "updater.h"
#include "common.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkReply>
#include <QProcess>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVersionNumber>

namespace {
const QString repository = "dominate88/MistBridge";

QString archiveName()
{
    // 安装版必须匹配构建矩阵，不能用便携包覆盖服务和卸载信息。
#ifdef MIST_IFW_TARGET
    return "MistBridge-ifw-" MIST_IFW_TARGET ".tar.gz";
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
    return "MistBridge-macos-arm64.tar.gz";
#elif defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    return "MistBridge-windows-x64.tar.gz";
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
    return "MistBridge-linux-x64.tar.gz";
#else
    return {};
#endif
}

QString targetDir()
{
    QDir dir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    dir.cdUp(); // Contents
    dir.cdUp(); // MistBridge.app
    if (!dir.dirName().endsWith(".app")) {
        return {};
    }
#ifndef MIST_IFW_TARGET
    return dir.canonicalPath();
#else
    dir.cdUp();
#endif
#elif defined(Q_OS_LINUX) && defined(MIST_IFW_TARGET)
    dir.cdUp();
#endif
    return dir.canonicalPath();
}

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", "MistBridge/" + appVersion.toLatin1());
    req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    return req;
}
}

Updater::Updater(QWidget *parent) : QObject(parent), window(parent) {}

void Updater::finish(const QString &message)
{
    if (progress) {
        progress->hide();
        progress->deleteLater();
        progress = nullptr;
    }
    stage.reset();
    if (interactive && !message.isEmpty()) {
        QMessageBox::information(window, tr("Software update"), message);
    }
    busy = false;
}

void Updater::check(bool manual)
{
    if (busy) {
        interactive |= manual;
        return;
    }
    busy = true;
    interactive = manual;
    auto *reply = network.get(request(QUrl("https://api.github.com/repos/" + repository + "/releases/latest")));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404) {
            return finish(tr("No public release is available yet."));
        }
        if (reply->error() != QNetworkReply::NoError) {
            return finish(tr("Cannot check GitHub Releases: %1").arg(reply->errorString()));
        }
        const auto release = QJsonDocument::fromJson(reply->readAll()).object();
        const QString tag = release["tag_name"].toString();
        const auto version = QRegularExpression("^v?([0-9]+\\.[0-9]+\\.[0-9]+)$").match(tag);
        if (!version.hasMatch() || release["draft"].toBool() || release["prerelease"].toBool()) {
            return finish(tr("Invalid release version."));
        }
        if (QVersionNumber::fromString(version.captured(1)) <= QVersionNumber::fromString(appVersion)) {
            return finish(tr("You already have the latest version."));
        }
        const QString name = archiveName();
        const QString url = "https://github.com/" + repository + "/releases/download/" + tag + "/" + name;
        for (const auto &item : release["assets"].toArray()) {
            const auto asset = item.toObject();
            if (name.isEmpty() || asset["name"].toString() != name || asset["browser_download_url"].toString() != url) {
                continue;
            }
            if (!QRegularExpression("^sha256:[0-9a-f]{64}$").match(asset["digest"].toString()).hasMatch()
                || asset["size"].toInteger() <= 0) {
                return finish(tr("Invalid update metadata."));
            }
            QMessageBox prompt(QMessageBox::Question, tr("Software update"),
                tr("Update MistBridge from %1 to %2? (%3 MB)\nThe VPN will disconnect and the app will restart.")
                    .arg(appVersion, tag).arg(asset["size"].toDouble() / 1048576, 0, 'f', 1),
                QMessageBox::Yes | QMessageBox::No, window);
            prompt.setTextFormat(Qt::PlainText);
            prompt.setDetailedText(release["body"].toString());
            prompt.setDefaultButton(QMessageBox::No);
            if (prompt.exec() != QMessageBox::Yes) {
                return finish();
            }
            interactive = true;
            return download(asset);
        }
        finish(tr("No compatible update package in this release."));
    });
}

void Updater::download(const QJsonObject &asset)
{
    // 便携版在同一文件系统暂存，支持原子重命名和失败回退。
#ifdef MIST_IFW_TARGET
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty() || !QDir().mkpath(base)) {
        return finish(tr("Cannot write to the update directory."));
    }
    // 维护工具退出后不再使用上次的本地仓库，下一次更新前清理。
    QDir cache(base);
    for (const auto &old : cache.entryInfoList({".mistbridge-??????"}, QDir::Dirs | QDir::Hidden | QDir::NoSymLinks)) {
        if (QFileInfo::exists(old.filePath() + "/Updates.xml") && old.lastModified().daysTo(QDateTime::currentDateTime()) > 0) {
            QDir(old.filePath()).removeRecursively();
        }
    }
#elif defined(Q_OS_MACOS)
    const QString base = QFileInfo(targetDir()).absolutePath();
#else
    const QString base = targetDir();
#endif
    if (targetDir().isEmpty() || base.isEmpty()) {
        return finish(tr("Cannot write to the update directory."));
    }
    stage = std::make_unique<QTemporaryDir>(base + "/.mistbridge-XXXXXX");
    auto file = std::make_shared<QFile>(stage->filePath("update.tar.gz"));
    if (!stage->isValid() || !file->open(QIODevice::WriteOnly)) {
        return finish(tr("Cannot write to the update directory."));
    }
    progress = new QProgressDialog(tr("Downloading update…"), tr("Cancel"), 0, 100, window);
    progress->setWindowModality(Qt::ApplicationModal);
    progress->setAutoClose(false);
    progress->setAutoReset(false);
    progress->show();
    auto *reply = network.get(request(QUrl(asset["browser_download_url"].toString())));
    auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    const auto size = asset["size"].toInteger();
    connect(progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, file, hash, size]() {
        const auto bytes = reply->readAll();
        if (file->pos() + bytes.size() > size || file->write(bytes) != bytes.size()) {
            reply->abort();
            return;
        }
        hash->addData(bytes);
        progress->setValue(int(file->pos() * 100 / size));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, hash, asset, size]() {
        reply->deleteLater();
        const bool complete = file->flush() && file->pos() == size;
        file->close();
        if (progress->wasCanceled()) {
            return finish();
        }
        if (reply->error() || !complete || hash->result().toHex() != asset["digest"].toString().mid(7).toLatin1()) {
            return finish(tr("Download failed or the file did not pass the integrity check."));
        }
        progress->setLabelText(tr("Preparing update…"));
        progress->setCancelButton(nullptr);
        progress->setRange(0, 0);
        auto *tar = new QProcess(this);
        tar->setWorkingDirectory(stage->path());
        connect(tar, &QProcess::errorOccurred, this, [this, tar](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                tar->deleteLater();
                finish(tr("Cannot extract the update."));
            }
        });
        connect(tar, &QProcess::finished, this, [this, tar](int code, QProcess::ExitStatus status) {
            tar->deleteLater();
            if (code != 0 || status != QProcess::NormalExit) {
                return finish(tr("Cannot extract the update."));
            }
            QFile::remove(stage->filePath("update.tar.gz"));
            install();
        });
#ifdef Q_OS_WIN
        const QString program = qEnvironmentVariable("SystemRoot") + "/System32/tar.exe";
#else
        const QString program = "/usr/bin/tar";
#endif
        tar->start(program, {"-xzf", "update.tar.gz"});
    });
}

void Updater::install()
{
    const QString target = targetDir();
    const QString path = stage->path();
    QString program;
    QStringList args;
#ifdef MIST_IFW_TARGET
    // 只使用刚校验过的本地仓库，服务的卸载和重装由 IFW 组件操作负责。
#ifdef Q_OS_MACOS
    program = target + "/uninstall.app/Contents/MacOS/uninstall";
#elif defined(Q_OS_WIN)
    program = target + "/uninstall.exe";
#else
    program = target + "/uninstall";
#endif
    if (!QFileInfo::exists(path + "/Updates.xml")) {
        return finish(tr("Invalid update metadata."));
    }
    args = {"--start-updater", "--set-temp-repository", QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)};
#else
    // 在独立进程中等待本进程释放可执行文件，参数不拼接进命令字符串。
#ifdef Q_OS_WIN
    const QString entry = "/bin/MistBridge.exe";
    QFile script(":/resource/update.ps1");
    if (!script.open(QIODevice::ReadOnly)) {
        return finish(tr("Cannot prepare the update helper."));
    }
    program = qEnvironmentVariable("SystemRoot") + "/System32/WindowsPowerShell/v1.0/powershell.exe";
    // 只传入固定资源和数字 PID，安装路径由工作目录取得，避免路径参与命令解析。
    args = {"-NoProfile", "-NonInteractive", "-Command",
            "$ClientPid = " + QString::number(QCoreApplication::applicationPid()) + "\n" + QString::fromUtf8(script.readAll())};
#else
#ifdef Q_OS_MACOS
    const QString entry = "/MistBridge.app/Contents/MacOS/MistBridge";
#else
    const QString entry = "/opt/mistbridge/bin/MistBridge";
#endif
    const QString script = "/update.sh";
    program = "/bin/sh";
    if (!QFile::copy(":/resource" + script, path + script)) {
        return finish(tr("Cannot prepare the update helper."));
    }
    args << path + script << QString::number(QCoreApplication::applicationPid()) << target;
#endif
    const QFileInfo executable(path + entry);
    if (!executable.isFile() || !executable.isExecutable()) {
        return finish(tr("Cannot prepare the update helper."));
    }
#endif
    if (!QProcess::startDetached(program, args, path)) {
        return finish(tr("Cannot start the update helper."));
    }
    stage->setAutoRemove(false);
    qApp->quit();
}
