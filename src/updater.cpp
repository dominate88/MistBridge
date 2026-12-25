#include "updater.h"
#include "common.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLocale>
#include <QTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkReply>
#include <QProcess>
#include <QDialog>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVersionNumber>

namespace {
const QString repository = "dominate88/MistBridge";

QString archiveName()
{
    // 安装版必须匹配构建矩阵，不能用便携包覆盖服务和卸载信息。
#ifdef MIST_MAC_PKG
    return "MistBridge-macOS-arm64.dmg";
#elif defined(MIST_IFW_TARGET)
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

// 复用网关弹窗的卡片样式，下载数字独立对齐，避免速率变化时标题移动。
struct Updater::ProgressDialog : QDialog {
    QLabel *title = new QLabel;
    QLabel *percent = new QLabel;
    QLabel *amount = new QLabel;
    QLabel *rate = new QLabel;
    QProgressBar *bar = new QProgressBar;
    QPushButton *cancel = new QPushButton(Updater::tr("Cancel"));
    bool canceled = false;

    explicit ProgressDialog(QWidget *parent) : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setWindowTitle(Updater::tr("Software update"));
        setWindowModality(Qt::ApplicationModal);
        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSizeConstraint(QLayout::SetFixedSize);
        auto *card = new QFrame;
        card->setObjectName("updateCard");
        outer->addWidget(card);
        auto *grid = new QGridLayout(card);
        grid->setContentsMargins(26, 24, 26, 22);
        grid->setSpacing(12);
        auto *logo = new QLabel;
        logo->setPixmap(QIcon(":/assets/mistbridge64.png").pixmap(QSize(36, 36)));
        title->setObjectName("updateTitle");
        percent->setObjectName("updatePercent");
        rate->setObjectName("updateRate");
        bar->setTextVisible(false);
        bar->setFixedHeight(8);
        grid->addWidget(logo, 0, 0);
        grid->addWidget(title, 0, 1);
        grid->addWidget(percent, 0, 2, Qt::AlignRight);
        grid->addWidget(bar, 1, 0, 1, 3);
        grid->addWidget(amount, 2, 0, 1, 2);
        grid->addWidget(rate, 2, 2, Qt::AlignRight);
        grid->addWidget(cancel, 3, 0, 1, 3, Qt::AlignRight);
        grid->setColumnStretch(1, 1);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    }

    void reject() override
    {
        // 解压阶段已无法取消，同步禁用 Esc 和系统关闭操作。
        if (cancel->isEnabled()) {
            canceled = true;
            QDialog::reject();
        }
    }
};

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
        const QString prefix = "https://github.com/" + repository + "/releases/download/" + tag + "/";
        for (const auto &item : release["assets"].toArray()) {
            const auto asset = item.toObject();
            const QString name = asset["name"].toString();
            // 手动 Release 会在磁盘映像名中带上完整标签。
            if (name.isEmpty() || asset["browser_download_url"].toString() != prefix + name) {
                continue;
            }
            if (name != archiveName()
#ifdef MIST_MAC_PKG
                && name != "MistBridge-" + tag + "-macOS-arm64.dmg"
#endif
            ) {
                continue;
            }
            if (!QRegularExpression("^sha256:[0-9a-f]{64}$").match(asset["digest"].toString()).hasMatch()
                || asset["size"].toInteger() <= 0) {
                return finish(tr("Invalid update metadata."));
            }
            QMessageBox prompt(QMessageBox::Question, tr("Software update"),
#ifdef MIST_MAC_PKG
                tr("Update MistBridge from %1 to %2? (%3 MB)\nThe VPN will disconnect. Open MistBridge.pkg in the disk image to install.")
#else
                tr("Update MistBridge from %1 to %2? (%3 MB)\nThe VPN will disconnect and the app will restart.")
#endif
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

// 中断后保留已写入的字节及对应的摘要，重试仍使用同一份发布信息。
struct Updater::Download {
    QFile file;
    QCryptographicHash hash{QCryptographicHash::Sha256};
    QUrl url;
    QByteArray digest;
    qint64 size;
    bool invalidResponse = false;
};

void Updater::download(const QJsonObject &asset)
{
    // 便携版在同一文件系统暂存，支持原子重命名和失败回退。
#if defined(MIST_IFW_TARGET) || defined(MIST_MAC_PKG)
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty() || !QDir().mkpath(base)) {
        return finish(tr("Cannot write to the update directory."));
    }
    // 下次更新时清理上一天留下的安装文件。
    QDir cache(base);
    for (const auto &old : cache.entryInfoList({".mistbridge-??????"}, QDir::Dirs | QDir::Hidden | QDir::NoSymLinks)) {
        if ((QFileInfo::exists(old.filePath() + "/Updates.xml") || QFileInfo::exists(old.filePath() + "/MistBridge.dmg"))
            && old.lastModified().daysTo(QDateTime::currentDateTime()) > 0) {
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
    auto job = std::make_shared<Download>();
#ifdef MIST_MAC_PKG
    job->file.setFileName(stage->filePath("MistBridge.dmg"));
#else
    job->file.setFileName(stage->filePath("update.tar.gz"));
#endif
    if (!stage->isValid() || !job->file.open(QIODevice::WriteOnly)) {
        return finish(tr("Cannot write to the update directory."));
    }
    job->url = QUrl(asset["browser_download_url"].toString());
    job->size = asset["size"].toInteger();
    job->digest = asset["digest"].toString().mid(7).toLatin1();
    progress = new ProgressDialog(window);
    transfer(job, 0);
    progress->show();
}

void Updater::transfer(const std::shared_ptr<Download> &job, int attempt)
{
    const auto offset = job->file.pos();
    auto req = request(job->url);
    // 保持响应与发布包逐字节一致，便于按文件偏移量续传和校验。
    req.setRawHeader("Accept-Encoding", "identity");
    if (offset > 0) {
        req.setRawHeader("Range", "bytes=" + QByteArray::number(offset) + "-");
    }
    auto *reply = network.get(req);
    connect(progress, &QDialog::rejected, reply, &QNetworkReply::abort);

    // 独立采样，避免每个数据块都触发模态对话框的事件循环，停顿时也能显示零速。
    auto *timer = new QTimer(reply);
    QElapsedTimer clock;
    clock.start();
    auto refresh = [this, job, attempt, clock, last = offset]() mutable {
        const auto done = job->file.pos();
        const auto speed = qMax<qint64>(0, done - last) * 1000 / qMax<qint64>(1, clock.restart());
        last = done;
        const QLocale locale;
        const auto title = attempt ? tr("Retrying download (%1/2)…").arg(attempt) : tr("Downloading update…");
        const int value = int(done * 100 / job->size);
        progress->title->setText(title);
        progress->percent->setText(QString::number(value) + "%");
        progress->amount->setText(locale.formattedDataSize(done) + " / " + locale.formattedDataSize(job->size));
        progress->rate->setText("↓  " + tr("%1/s").arg(locale.formattedDataSize(speed)));
        progress->bar->setValue(value);
    };

    connect(reply, &QNetworkReply::readyRead, this, [reply, job, offset, first = true]() mutable {
        const auto bytes = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status != 200 && status != 206) {
            return; // 重定向和错误页的正文不属于安装包。
        }
        if (first) {
            first = false;
            if (status == 206 && !reply->rawHeader("Content-Range").startsWith("bytes " + QByteArray::number(offset) + "-")) {
                job->invalidResponse = true;
                return reply->abort();
            }
            // 服务端忽略 Range 时从头覆盖，不能把整个包拼到旧数据后。
            if (status == 200 && offset > 0) {
                job->hash.reset();
                if (!job->file.resize(0) || !job->file.seek(0)) {
                    return reply->abort();
                }
            }
        }
        job->invalidResponse = bytes.size() > job->size - job->file.pos();
        if (job->invalidResponse || job->file.write(bytes) != bytes.size()) {
            return reply->abort();
        }
        job->hash.addData(bytes);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, job, attempt, timer]() {
        timer->stop();
        reply->deleteLater();
        if (progress->canceled) {
            job->file.close();
            return finish();
        }
        const auto done = job->file.pos();
        const auto error = reply->error();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // Qt 的传输超时也可能表现为请求被取消，用户取消已在上方处理。
        const bool interrupted = (error == QNetworkReply::OperationCanceledError && !job->invalidResponse)
            || error == QNetworkReply::RemoteHostClosedError
            || error == QNetworkReply::TimeoutError || error == QNetworkReply::TemporaryNetworkFailureError
            || (error == QNetworkReply::NoError && (status == 200 || status == 206) && done < job->size);
        if (interrupted && done < job->size && attempt < 2 && job->file.error() == QFile::NoError) {
            return transfer(job, attempt + 1);
        }
        const bool written = job->file.error() == QFile::NoError && job->file.flush();
        job->file.close();
        if (!written) {
            return finish(tr("Cannot write to the update directory."));
        }
        if (status >= 400) {
            return finish(tr("Update download failed (HTTP %1).").arg(status));
        }
        if (job->invalidResponse) {
            return finish(tr("Invalid download range or oversized update package."));
        }
        if (error == QNetworkReply::OperationCanceledError || error == QNetworkReply::TimeoutError) {
            return finish(tr("Update download timed out."));
        }
        if (error != QNetworkReply::NoError) {
            return finish(tr("Update download failed: %1").arg(reply->errorString()));
        }
        if (done != job->size) {
            return finish(tr("Incomplete download: %1 of %2 bytes.").arg(done).arg(job->size));
        }
        if (job->hash.result().toHex() != job->digest) {
            return finish(tr("Update package failed SHA-256 verification."));
        }
#ifdef MIST_MAC_PKG
        // 经摘要校验后交给系统挂载，由用户在原生安装器中确认权限。
        if (!QProcess::startDetached("/usr/bin/open", {job->file.fileName()})) {
            return finish(tr("Cannot start the update helper."));
        }
        stage->setAutoRemove(false);
        qApp->quit();
#else
        extract();
#endif
    });
    connect(timer, &QTimer::timeout, this, refresh);
    timer->start(500);
    refresh();
}

void Updater::extract()
{
    progress->title->setText(tr("Preparing update…"));
    progress->percent->setText("100%");
    progress->bar->setValue(100);
    progress->amount->clear();
    progress->rate->clear();
    progress->cancel->setEnabled(false);
    progress->cancel->hide();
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
