#ifndef QTSYNC_WINDOW_H
#define QTSYNC_WINDOW_H

#include <QtWidgets>

#include "engine.h"

/*
 * MainWindow
 *
 * */

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const bool serverMode, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void createViewer();
    void createTray();
    void bind();
    void updateFileList();
    void updateSyncButton();

    void setMode(const int index);
    void connectionSettings();
    void toggleServer();
    void toggleClient();
    void showDeletions(const QStringList &paths);
    void setIndicator(const QString &text, const QString &color);
    void appendLog(const QString &message);
    void notify(const QString &message);
    QIcon makeIcon(const QColor &color) const;

private:
    QThread worker_;
    Engine *engine_;
    QSettings settings_;

    QListWidget *navigation_;
    QListWidget *resources_;
    QStackedWidget *pages_;

    QLabel *title_;
    QLabel *subtitle_;
    QLabel *badge_;
    QLabel *endpoint_;
    QLabel *counter_;
    QLabel *activity_;
    QLabel *progressText_;

    QLineEdit *passwordView_;
    QLineEdit *passwordInput_;
    QLineEdit *destination_;

    QPushButton *settingsButton_;
    QPushButton *serverButton_;
    QPushButton *connectButton_;
    QPushButton *syncButton_;
    QPushButton *addFolder_;
    QPushButton *addFiles_;
    QPushButton *remove_;
    QPushButton *chooseDestination_;
    QPushButton *exitButton_;
    QPushButton *copyPasswordButton_;
    QPushButton *generatePasswordButton_;
    QPushButton *clearJournalButton_;
    QCheckBox *showPasswordBox_;

    QTreeWidget *files_;
    QCheckBox *showAllFilesBox_;
    QVariantList fileEntries_;
    bool serverFileList_ = false;
    QPlainTextEdit *journal_;
    QProgressBar *progressBar_;
    QSystemTrayIcon *tray_;

    bool running_ = false;
    bool connected_ = false;
    bool busy_ = false;
    bool quitting_ = false;
    bool dirty_ = false;
    bool engineReady_ = false;

    QString serverAddress_;
    QString clientHost_;
    QString serverUuid_;

    int serverPort_ = 45454;
    int clientPort_ = 45454;
};

void applyTheme(QApplication &app);
QIcon applicationIcon(const QColor &color);

#endif // QTSYNC_WINDOW_H
