#include "splittunnel.h"
#include <QtWidgets>
#include <QHostAddress>

SplitTunnel::SplitTunnel(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(40, 14, 40, 14);
    auto *header = new QHBoxLayout;
    auto *back = new QPushButton("‹");
    back->setObjectName("splitBack");
    back->setFixedWidth(36);
    connect(back, &QPushButton::clicked, this, &SplitTunnel::finished);
    auto *title = new QLabel(tr("Gateway routes (read-only)"));
    title->setObjectName("splitTitle");
    header->addWidget(back);
    header->addWidget(title, 1);
    root->addLayout(header);
    hint = new QLabel;
    hint->setWordWrap(true);
    root->addWidget(hint);
    rules = new QListWidget;
    rules->setObjectName("splitRules");
    rules->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(rules, 1);
    setStatus({});
}

void SplitTunnel::setStatus(const QJsonObject &status)
{
    rules->clear();
    if (!status.contains("SplitInclude")) {
        hint->setText(tr("Routes are retrieved when the VPN connects."));
        return;
    }
    hint->setText(status["SplitInclude"].toArray().isEmpty()
        ? tr("All IPv4 traffic uses the VPN except excluded destinations.")
        : tr("Only included destinations use the VPN."));
    // 将网关的点分掩码统一显示为 CIDR，域名按原值展示。
    auto append = [this, &status](const QString &key, const QString &label, bool subnet) {
        const auto entries = status[key].toArray();
        for (const auto &entry : entries) {
            QString value = entry.toString();
            if (subnet) {
                const auto prefix = QHostAddress::parseSubnet(value);
                if (prefix.second >= 0) {
                    value = prefix.first.toString() + "/" + QString::number(prefix.second);
                }
            }
            if (!value.isEmpty()) {
                rules->addItem(label + "    " + value);
            }
        }
    };
    append("SplitInclude", tr("Include"), true);
    append("SplitExclude", tr("Exclude"), true);
    append("DynamicSplitIncludeDomains", tr("Include"), false);
    append("DynamicSplitExcludeDomains", tr("Exclude"), false);
}
