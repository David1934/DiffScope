#ifndef QWM_FILECOMPAREDIALOG_H
#define QWM_FILECOMPAREDIALOG_H

#include <QDialog>
#include <QString>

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

private slots:
    void browseLeft();
    void browseRight();
    void accept() override;

private:
    QComboBox* m_leftCombo = nullptr;
    QComboBox* m_rightCombo = nullptr;
};

} // namespace qwm

#endif // QWM_FILECOMPAREDIALOG_H
