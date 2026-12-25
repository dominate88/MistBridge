#pragma once

#include <QUrl>
#include <functional>

class QWidget;

// 空结果表示页面加载失败，成功时只回传本次认证令牌。
QWidget *createWebAuth(QWidget *parent, const QUrl &url, std::function<void(QString)> callback);
