#include "mainwidget.h"
#include "gamewidget.h"
#include "ui_mainwidget.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QInputDialog>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QPair>
#include <QPushButton>
#include <QSettings>
#include <QTimer>

#include <algorithm>

namespace {

// 按按钮上的文字找控件。这样你在 Designer 里给按钮换 objectName，也不用改这边的代码。
QPushButton *findButton(const QWidget *root, const QString &text, bool exact = false)
{
    const QList<QPushButton *> buttons = root->findChildren<QPushButton *>();
    for (QPushButton *b : buttons) {
        const QString t = b->text().trimmed();
        if (exact ? (t == text) : t.contains(text))
            return b;
    }
    return nullptr;
}

} // namespace

MainWidget::MainWidget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::MainWidget)
{
    ui->setupUi(this);

    // 深色主题：与棋盘底色 (#181B22) 保持一致，圆角按钮 + 悬停反馈
    setStyleSheet(QStringLiteral(R"(
        MainWidget { background: #181B22; }
        QLabel { color: #E8EAF0; }
        QLabel#titleLabel { font-size: 22px; font-weight: 700; letter-spacing: 3px; color: #F4F6FA; }
        QLabel#scoreLabel { font-size: 18px; font-weight: 600; color: #FFD166; }
        QComboBox, QPushButton {
            background: #262B36;
            border: 1px solid #3A4150;
            border-radius: 10px;
            padding: 8px 16px;
            color: #E8EAF0;
        }
        QComboBox:hover, QPushButton:hover { background: #2F3644; border-color: #4C566A; }
        QComboBox:pressed, QPushButton:pressed { background: #1F2530; }
        QComboBox::drop-down { border: none; width: 24px; }
        QComboBox QAbstractItemView {
            background: #262B36; color: #E8EAF0;
            selection-background-color: #3D7BD6;
        }
        QMessageBox { background: #1D222B; }
    )"));

    // 棋盘 → 外壳：分数变了就刷新标签，同时记住当前分数（「记录」要用）
    connect(ui->boardView, &GameWidget::scoreChanged, this, [this](int score) {
        m_score = score;
        if (ui->boardView->mode() == GameWidget::ModeTarget)
            ui->scoreLabel->setText(
                tr("分数：%1 / %2").arg(score).arg(ui->boardView->targetScore()));
        else
            ui->scoreLabel->setText(tr("分数：%1").arg(score));
    });

    // 模式下拉框：切换模式（棋盘会重开一局）
    connect(ui->modeCombo, &QComboBox::currentIndexChanged,
            this, &MainWidget::onModeChanged);

    // 棋盘那边改了模式时，同步外壳的按钮状态
    connect(ui->boardView, &GameWidget::modeChanged, this, [this] {
        updateModeUi();
    });

    // 目标分模式：达标 → 弹框
    connect(ui->boardView, &GameWidget::targetReached, this, [this](int target) {
        QTimer::singleShot(0, this, [this, target] {
            QMessageBox::information(this, tr("通关"),
                                     tr("恭喜！已达成目标 %1 分。\n要点「重新开始」才能再来一局。")
                                         .arg(target));
        });
    });

    // 死局：棋盘已自动重排 → 弹提示框告诉玩家
    connect(ui->boardView, &GameWidget::boardReshuffled, this, [this] {
        // 用 singleShot(0) 把弹框推迟到下一轮事件循环：
        // 这样棋盘会先重画成"重排后的新棋盘"，提示框再盖上去。
        // 否则玩家看到的是"旧棋盘 + 提示框"，会以为框弹了但棋盘没动。
        QTimer::singleShot(0, this, [this] {
            QMessageBox::information(this, tr("提示"),
                                     tr("没有可以消除的走法，棋盘已自动重排。"));
        });
    });

    // 每步操作结算完都会发一次 —— 打印到「应用程序输出」，
    // 用来验证两张线性表（操作序列 + 得分）始终同步。
    connect(ui->boardView, &GameWidget::moveLogged, this,
            [](const QString &move, int scoreAfter) {
                qDebug().noquote() << "第" << move << "步 → 累计分数" << scoreAfter;
            });

    // 重新开始
    connect(ui->restartButton, &QPushButton::clicked, ui->boardView, &GameWidget::restart);

    // 「记录」：精确匹配，免得和「历史记录」混淆
    if (QPushButton *b = findButton(this, tr("记录"), true))
        connect(b, &QPushButton::clicked, this, &MainWidget::onRecordClicked);

    // 「历史记录」：包含匹配
    if (QPushButton *b = findButton(this, tr("历史")))
        connect(b, &QPushButton::clicked, this, &MainWidget::onHistoryClicked);

    // 「回退」：文字写「回退」或「撤销」都能认出来
    QPushButton *undoBtn = findButton(this, tr("回退"));
    if (!undoBtn)
        undoBtn = findButton(this, tr("撤销"));
    if (undoBtn)
        connect(undoBtn, &QPushButton::clicked, ui->boardView, &GameWidget::undo);

    // 【动画钩子】每层连锁的每一小步都会发一次 cascadeStep(层数, 阶段, 数量)。
    // 现在还没做动画，所以默认不接。等要写动画时，把下面这段注释打开，
    // 运行后就能在「应用程序输出」里看到完整的连锁时序（记得 #include <QDebug>）：
    //
    // connect(ui->boardView, &GameWidget::cascadeStep, this,
    //         [](int level, int step, int count) {
    //             const char *phase = step == GameWidget::StepClear ? "消除"
    //                               : step == GameWidget::StepFall  ? "下落"
    //                                                              : "补充";
    //             qDebug() << "第" << level << "层" << phase << count << "个";
    //         });

    loadRecords();     // 启动时把磁盘上的记录读进来
    updateModeUi();    // 按当前模式刷新按钮可用性和分数标签
}

MainWidget::~MainWidget()
{
    delete ui;
}

// ------------------------------------------------------------------ 模式

// 下拉框切换：0 = 目标分模式，1 = 无尽模式
void MainWidget::onModeChanged(int index)
{
    ui->boardView->setMode(index == 0 ? GameWidget::ModeTarget
                                      : GameWidget::ModeEndless);
    updateModeUi();
}

// 按当前模式：启用/禁用「记录」「历史记录」，并刷新分数标签
void MainWidget::updateModeUi()
{
    const bool endless = (ui->boardView->mode() == GameWidget::ModeEndless);

    // 「记录」「历史记录」只有无尽模式才能点
    if (QPushButton *b = findButton(this, tr("记录"), true))
        b->setEnabled(endless);
    if (QPushButton *b = findButton(this, tr("历史")))
        b->setEnabled(endless);

    // 分数标签：目标分模式显示 "分数：x / 300"，无尽模式只显示分数
    if (endless)
        ui->scoreLabel->setText(tr("分数：%1").arg(m_score));
    else
        ui->scoreLabel->setText(
            tr("分数：%1 / %2").arg(m_score).arg(ui->boardView->targetScore()));
}

// ------------------------------------------------------------------ 存取

QString MainWidget::iniPath()
{
    // 记录文件跟 exe 放在同一个文件夹里，方便直接打开看内容。
    // 想让「清除构建」也不丢记录，可以换成：
    //   QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("records.ini"));
}

void MainWidget::loadRecords()
{
    m_records.clear();

    QSettings ini(iniPath(), QSettings::IniFormat);
    ini.beginGroup(QStringLiteral("records"));

    const QStringList names = ini.childKeys();       // 这一组里所有的用户名
    for (const QString &name : names)
        m_records.insert(name, ini.value(name).toInt());

    ini.endGroup();
}

void MainWidget::saveRecords() const
{
    QSettings ini(iniPath(), QSettings::IniFormat);
    ini.beginGroup(QStringLiteral("records"));

    // 先清空这一组，保证文件和内存里的表完全一致
    const QStringList oldKeys = ini.childKeys();
    for (const QString &key : oldKeys)
        ini.remove(key);

    for (auto it = m_records.cbegin(); it != m_records.cend(); ++it)
        ini.setValue(it.key(), it.value());

    ini.endGroup();
}

// ------------------------------------------------------------------ 按钮

void MainWidget::onRecordClicked()
{
    bool ok = false;
    QString name = QInputDialog::getText(this, tr("记录成绩"),
                                         tr("输入用户名（本次 %1 分）：").arg(m_score),
                                         QLineEdit::Normal, QString(), &ok);
    name = name.trimmed();

    if (!ok || name.isEmpty())
        return;      // 点了取消，或者没填名字

    // '/' 在 ini 文件里是分组分隔符，用户名里不能出现
    name.replace(QLatin1Char('/'), QLatin1Char('_'));

    // 同一个人玩了很多次，只保留最高分。想改成每次都覆盖，把下面这个 if 删掉即可
    const int old = m_records.value(name, -1);
    if (old >= m_score) {
        QMessageBox::information(this, tr("记录成绩"),
                                 tr("「%1」已有更高的记录 %2 分，本次 %3 分没有保存。")
                                     .arg(name).arg(old).arg(m_score));
        return;
    }

    m_records.insert(name, m_score);      // 键值对：用户名 -> 分数
    saveRecords();                        // 落盘，下次打开还在

    QMessageBox::information(this, tr("记录成绩"),
                             tr("已保存：%1 → %2 分").arg(name).arg(m_score));
}

void MainWidget::onHistoryClicked()
{
    if (m_records.isEmpty()) {
        QMessageBox::information(this, tr("历史记录"), tr("还没有任何记录。"));
        return;
    }

    // QHash 本身是无序的，先倒进列表再按分数从高到低排序
    QList<QPair<QString, int>> list;
    list.reserve(m_records.size());
    for (auto it = m_records.cbegin(); it != m_records.cend(); ++it)
        list.append(qMakePair(it.key(), it.value()));

    std::sort(list.begin(), list.end(),
              [](const QPair<QString, int> &a, const QPair<QString, int> &b) {
                  return a.second > b.second;
              });

    QString text;
    int rank = 1;
    for (const QPair<QString, int> &p : list)
        text += QStringLiteral("%1. %2    %3 分\n").arg(rank++).arg(p.first).arg(p.second);

    QMessageBox::information(this,
                             tr("历史记录（共 %1 条）").arg(int(list.size())),
                             text);
}
