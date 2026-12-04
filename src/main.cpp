// 程序入口：把控制器、视图和按钮接起来。
#include <QApplication>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

#include "game/gamecontroller.h"
#include "ui/gameview.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("宝石消消乐 · 数据结构综合实训"));

    auto* central = new QWidget(&window);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(16, 14, 16, 12);
    root->setSpacing(10);

    auto* bar = new QHBoxLayout();
    auto* scoreLabel = new QLabel(central);
    auto* movesLabel = new QLabel(central);
    auto* newButton = new QPushButton(QStringLiteral("新游戏"), central);
    auto* undoButton = new QPushButton(QStringLiteral("撤销"), central);
    auto* saveButton = new QPushButton(QStringLiteral("存档"), central);
    auto* loadButton = new QPushButton(QStringLiteral("读档"), central);

    bar->addWidget(scoreLabel);
    bar->addWidget(movesLabel);
    bar->addStretch(1);
    bar->addWidget(newButton);
    bar->addWidget(undoButton);
    bar->addWidget(saveButton);
    bar->addWidget(loadButton);
    root->addLayout(bar);

    auto* view = new GameView(central);
    root->addWidget(view, 1);

    auto* status = new QLabel(central);
    status->setWordWrap(true);
    root->addWidget(status);

    window.setCentralWidget(central);
    window.resize(720, 820);

    GameController controller;

    QObject::connect(view, &GameView::cellClicked, &controller, &GameController::onCellClicked);
    QObject::connect(newButton, &QPushButton::clicked, &controller,
                     [&controller]() { controller.newGame(); });
    QObject::connect(undoButton, &QPushButton::clicked, &controller,
                     [&controller]() { controller.undoMove(); });
    QObject::connect(saveButton, &QPushButton::clicked, &window,
                     [&controller, &window]() {
                         const QString path = QFileDialog::getSaveFileName(
                             &window, QStringLiteral("保存游戏"), QStringLiteral("save.json"));
                         if (!path.isEmpty()) controller.saveGame(path);
                     });
    QObject::connect(loadButton, &QPushButton::clicked, &window,
                     [&controller, &window]() {
                         const QString path = QFileDialog::getOpenFileName(
                             &window, QStringLiteral("读取游戏"), QString(),
                             QStringLiteral("存档 (*.json);;所有文件 (*)"));
                         if (!path.isEmpty()) controller.loadGame(path);
                     });

    QObject::connect(&controller, &GameController::boardChanged, view, [&]() {
        view->setGrid(controller.board().grid());
        view->setSpecials(controller.board().specialGrid());
    });
    QObject::connect(&controller, &GameController::selectionChanged, view, [&]() {
        view->setSelection(controller.selectedRow(), controller.selectedCol());
    });
    QObject::connect(&controller, &GameController::clearFlash, view, &GameView::flashCells);
    QObject::connect(&controller, &GameController::scoreChanged, scoreLabel,
                     [scoreLabel](int score) {
                         scoreLabel->setText(QStringLiteral("得分：%1").arg(score));
                     });
    QObject::connect(&controller, &GameController::movesChanged, movesLabel,
                     [movesLabel](int moves) {
                         movesLabel->setText(QStringLiteral("剩余步数：%1").arg(moves));
                     });
    QObject::connect(&controller, &GameController::statusMessage, status,
                     [status](const QString& text) { status->setText(text); });
    QObject::connect(&controller, &GameController::gameOver, &window, [&window](bool win) {
        QMessageBox::information(&window, QStringLiteral("回合结束"),
                                 win ? QStringLiteral("目标达成，通关！")
                                     : QStringLiteral("步数用尽，再来一局？"));
    });

    // 调试快捷键：Ctrl+1 横火箭，Ctrl+2 竖火箭，Ctrl+3 炸弹，Ctrl+4 彩虹
    const char* debugKeys[] = {"Ctrl+1", "Ctrl+2", "Ctrl+3", "Ctrl+4"};
    for (int kind = 1; kind <= 4; ++kind) {
        auto* shortcut = new QShortcut(QKeySequence(QString::fromLatin1(debugKeys[kind - 1])), &window);
        QObject::connect(shortcut, &QShortcut::activated, &controller,
                         [&controller, kind]() { controller.debugAddSpecial(kind); });
    }

    controller.newGame();  // 连接完成后再刷一次初始状态
    window.show();
    return app.exec();
}
