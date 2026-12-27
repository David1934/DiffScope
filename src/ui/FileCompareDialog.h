#ifndef QWM_FILECOMPAREDIALOG_H
#define QWM_FILECOMPAREDIALOG_H

#include <QDialog>
#include <QString>
#include <QStringList>

class QComboBox;

namespace qwm {

// 文件历史下拉列表保留的最大条目数。
#define FILE_HISTORY_LIMIT 10

// 文件比较选择对话框：左右各一个可编辑下拉框（带历史）+ 浏览按钮。
class FileCompareDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FileCompareDialog(QWidget* parent = nullptr);

    QString leftFile() const;
    QString rightFile() const;

    // 将拖入的文件路径填入输入框：两个文件依次填入左、右两侧；
    // 单个文件按 preferredSide（0 左、1 右，其他默认左侧）覆盖对应输入框。
    void setFilePaths(const QStringList& paths, int preferredSide = -1);
    // 根据拖放落点的全局坐标判断落入左侧(0)还是右侧(1)输入框区域。
    int dropSideAt(const QPoint& globalPos) const;

private slots:
    void browseLeft();
    void browseRight();
    void accept() override;

private:
    QComboBox* m_leftCombo = nullptr;
    QComboBox* m_rightCombo = nullptr;
    QWidget* m_leftRow = nullptr;
    QWidget* m_rightRow = nullptr;
};

} // namespace qwm

#endif // QWM_FILECOMPAREDIALOG_H
