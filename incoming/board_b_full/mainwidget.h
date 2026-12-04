#ifndef MAINWIDGET_H
#define MAINWIDGET_H

#include <QHash>
#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWidget;
}
QT_END_NAMESPACE

class MainWidget : public QWidget
{
    Q_OBJECT

public:
    explicit MainWidget(QWidget *parent = nullptr);
    ~MainWidget() override;

private slots:
    void onRecordClicked();     // 「记录」：问用户名，存成 用户名 -> 分数
    void onHistoryClicked();    // 「历史记录」：按分数从高到低显示
    void onModeChanged(int index);   // 模式下拉框切换

private:
    void loadRecords();         // 从 records.ini 读进 m_records
    void saveRecords() const;   // 把 m_records 写回 records.ini
    static QString iniPath();   // 记录文件的完整路径
    void updateModeUi();        // 按当前模式启用/禁用按钮、刷新分数标签

    Ui::MainWidget *ui;

    QHash<QString, int> m_records;   // 键值对表：用户名 -> 分数
    int m_score = 0;                 // 当前这一局的分数
};

#endif // MAINWIDGET_H
