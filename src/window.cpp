#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QTreeWidget>
#include <QSystemTrayIcon>
#include <QRandomGenerator>

#include "window.h"

static QLabel *label(const QString &text, const char *name = "") {
    QLabel *w = new QLabel(text);
    w->setObjectName(name);
    return w;
}

static QPushButton *button(const QString &text, const char *name = "") {
    QPushButton *w = new QPushButton(text);
    w->setObjectName(name);
    w->setCursor(Qt::PointingHandCursor);
    return w;
}

static QFrame *card() {
    QFrame *w = new QFrame;
    w->setObjectName("card");
    return w;
}

static QString generateServerPassword() {
    const QString alphabet = QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");
    QString password;
    password.reserve(8);

    for (int index = 0; index < 8; ++index) {
        password.append(alphabet.at(QRandomGenerator::system()->bounded(alphabet.size())));
    }

    return password;
}

void applyTheme(QApplication &app) {
    app.setStyle("Fusion");
    app.setFont(QFont("Segoe UI", 10));
    QPalette p;
    p.setColor(QPalette::Window, QColor("#171b26"));
    p.setColor(QPalette::WindowText, QColor("#e8ebf3"));
    p.setColor(QPalette::Base, QColor("#1c2130"));
    p.setColor(QPalette::AlternateBase, QColor("#202636"));
    p.setColor(QPalette::Text, QColor("#e8ebf3"));
    p.setColor(QPalette::Button, QColor("#2a3145"));
    p.setColor(QPalette::ButtonText, QColor("#e8ebf3"));
    p.setColor(QPalette::Highlight, QColor("#3d5267"));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Disabled, QPalette::Text, QColor("#68748a"));
    p.setColor(QPalette::ToolTipBase, QColor("#293248"));
    p.setColor(QPalette::ToolTipText, QColor("#e8ebf3"));
    app.setPalette(p);
    app.setStyleSheet(R"(
        QMainWindow, QDialog { background: #171b26; color: #e8ebf3; }
        QWidget { color: #e8ebf3; }
        QLabel { background: transparent; }
        QLabel#brand { font-size: 20px; font-weight: 700; color: #70ddc8; }
        QLabel#title { font-size: 27px; font-weight: 600; }
        QLabel#section { font-size: 15px; font-weight: 600; }
        QLabel#eyebrow { color: #a89ae9; font-size: 10px; font-weight: 700; }
        QLabel#muted { color: #9aa7bf; }
        QLabel#metric { color: #70ddc8; font-size: 22px; font-weight: 600; }
        QFrame#sidebar { background: #11151e; border-right: 1px solid #2a3142; }
        QFrame#card { background: #202636; border: 1px solid #30394e; border-radius: 12px; }
        QListWidget#nav { background: transparent; border: none; outline: none; font-size: 13px; }
        QListWidget#nav::item { padding: 14px 12px; margin: 4px 0; border-radius: 7px; color: #9aa7bf; }
        QListWidget#nav::item:selected { background: #263d43; color: #80e5d0; border-left: 3px solid #70ddc8; }
        QPushButton { background: #2b3449; border: 1px solid #3a4760; border-radius: 7px; padding: 9px 14px; font-weight: 600; }
        QPushButton:hover { background: #35435c; border-color: #66748c; }
        QPushButton:pressed { background: #202b40; }
        QPushButton:disabled { background: #252b3a; color: #626e83; border-color: #30384a; }
        QPushButton#primary { background: #65d8bf; color: #102b2a; border-color: #65d8bf; }
        QPushButton#primary:hover { background: #91ead6; }
        QPushButton#primary:disabled { background: #304941; color: #82988f; border-color: #304941; }
        QPushButton#purple { background: #8e78cf; color: white; border-color: #9d89dc; }
        QPushButton#danger { background: #51323e; color: #ffb8bf; border-color: #80515b; }
        QLineEdit, QPlainTextEdit, QListWidget, QTreeWidget, QSpinBox { background: #191f2c; border: 1px solid #344057; border-radius: 6px; padding: 7px; selection-background-color: #355a62; }
        QLineEdit:focus, QSpinBox:focus { border-color: #65d8bf; }
        QTreeWidget { border: none; padding: 0; alternate-background-color: #232b3c; }
        QTreeWidget::item { padding: 9px 5px; border-bottom: 1px solid #2b3345; }
        QHeaderView::section { background: #293247; color: #aab8cf; border: none; border-bottom: 1px solid #3a455d; padding: 10px 8px; font-weight: 600; }
        QPlainTextEdit { font-family: Consolas; font-size: 12px; color: #abbcd2; }
        QPlainTextEdit#deletionList { font-family: 'Segoe UI'; font-size: 14px; padding: 12px; }
        QProgressBar { background: #111823; border: none; border-radius: 3px; height: 6px; max-height: 6px; }
        QProgressBar::chunk { background: #65d8bf; border-radius: 3px; }
        QScrollBar:vertical { width: 9px; background: transparent; }
        QScrollBar::handle:vertical { background: #42506b; border-radius: 4px; min-height: 25px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QMenu { background: #20283a; border: 1px solid #42506b; padding: 5px; }
        QMenu::item { padding: 7px 22px; }
        QMenu::item:selected { background: #355a62; }
        QToolTip { background: #293248; color: #e8ebf3; border: 1px solid #526079; padding: 6px; }
    )");
}

/*
 * MainWindow
 *
 * */

MainWindow::MainWindow(const bool serverMode, QWidget *parent) : QMainWindow(parent), settings_("QtSyncProject", "QtSync") {
    serverAddress_ = settings_.value("server/address", "0.0.0.0").toString();
    serverPort_ = settings_.value("server/port", 45454).toInt();
    clientHost_ = settings_.value("client/host", "127.0.0.1").toString();
    clientPort_ = settings_.value("client/port", 45454).toInt();
    serverUuid_ = settings_.value("server/id").toString();
    if (serverUuid_.isEmpty()) {
        serverUuid_ = Sync::nonce();
        settings_.setValue("server/id", serverUuid_);
    }
    engine_ = nullptr;
    // Construct all networking objects in their worker thread.
    QObject *context = new QObject;
    context->moveToThread(&worker_);
    connect(&worker_, &QThread::finished, context, &QObject::deleteLater);
    worker_.start();
    QMetaObject::invokeMethod(
            context,
            [this, context] {
                engine_ = new Engine(context);
            },
            Qt::BlockingQueuedConnection);

    createViewer();
    createTray();
    bind();

    navigation_->setCurrentRow(serverMode ? 0 : 1);
    appendLog("SynchronizeRU готов к работе. Сравнение файлов: SHA-256.");
}

void MainWindow::createViewer() {
    setWindowTitle("SynchronizeRU — синхронизация файлов");
    resize(1260, 1020);
    setMinimumSize(1050, 750);

    QWidget *centralWidget = new QWidget;
    setCentralWidget(centralWidget);

    QHBoxLayout *mainLayout = new QHBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    QFrame *sidePanel = new QFrame;
    sidePanel->setObjectName("sidebar");
    sidePanel->setFixedWidth(270);

    QVBoxLayout *navigationLayout = new QVBoxLayout(sidePanel);
    navigationLayout->setContentsMargins(18, 30, 18, 22);
    navigationLayout->setSpacing(14);
    navigationLayout->addWidget(label("◈  SynchronizeRU", "brand"));
    navigationLayout->addWidget(label("ФАЙЛЫ В ОДНОМ РИТМЕ", "eyebrow"));
    navigationLayout->addSpacing(25);
    navigationLayout->addWidget(label("РАБОЧИЙ РЕЖИМ", "muted"));
    navigation_ = new QListWidget;
    navigation_->setObjectName("nav");
    navigation_->addItems({"◉   Сервер", "⇄   Клиент"});
    navigation_->setFixedHeight(135);
    navigationLayout->addWidget(navigation_);

    QLabel *sidePanelNote = label("SHA-256\nДвусторонний обмен\nКонтроль конфликтов", "muted");
    sidePanelNote->setWordWrap(true);
    navigationLayout->addWidget(sidePanelNote);
    navigationLayout->addStretch();
    settingsButton_ = button("⚙  Подключение");
    navigationLayout->addWidget(settingsButton_);

    QLabel *trayHintLabel = label("Закрытие окна сворачивает\nприложение в трей.", "muted");
    trayHintLabel->setWordWrap(true);
    navigationLayout->addWidget(trayHintLabel);
    exitButton_ = button("Выйти из приложения");
    navigationLayout->addWidget(exitButton_);
    mainLayout->addWidget(sidePanel);

    QWidget *contentWidget = new QWidget;

    QVBoxLayout *contentLayout = new QVBoxLayout(contentWidget);
    contentLayout->setContentsMargins(28, 25, 28, 22);
    contentLayout->setSpacing(16);

    QScrollArea *contentScrollArea = new QScrollArea;
    contentScrollArea->setFrameShape(QFrame::NoFrame);
    contentScrollArea->setWidgetResizable(true);
    contentScrollArea->setWidget(contentWidget);
    mainLayout->addWidget(contentScrollArea, 1);

    QHBoxLayout *headerLayout = new QHBoxLayout;

    QVBoxLayout *titleLayout = new QVBoxLayout;
    titleLayout->addWidget(label("WORKSPACE  /  СИНХРОНИЗАЦИЯ", "eyebrow"));
    title_ = label({}, "title");
    titleLayout->addWidget(title_);
    subtitle_ = label({}, "muted");
    subtitle_->setWordWrap(true);
    titleLayout->addWidget(subtitle_);
    headerLayout->addLayout(titleLayout, 1);
    badge_ = label("○  Не подключено");
    badge_->setAlignment(Qt::AlignCenter);
    badge_->setMinimumWidth(165);
    badge_->setFixedHeight(36);
    headerLayout->addWidget(badge_, 0, Qt::AlignVCenter);
    contentLayout->addLayout(headerLayout);

    QHBoxLayout *networkLayout = new QHBoxLayout;
    endpoint_ = label({}, "muted");
    networkLayout->addWidget(endpoint_, 1);

    QLabel *connectionScopeLabel = label("ЛОКАЛЬНАЯ СЕТЬ  •  TCP", "eyebrow");
    networkLayout->addWidget(connectionScopeLabel);
    contentLayout->addLayout(networkLayout);

    pages_ = new QStackedWidget;
    contentLayout->addWidget(pages_);

    QFrame *serverCard = card();

    QVBoxLayout *serverLayout = new QVBoxLayout(serverCard);
    serverLayout->setContentsMargins(18, 16, 18, 16);
    serverLayout->setSpacing(10);

    QHBoxLayout *serverHeaderLayout = new QHBoxLayout;
    serverHeaderLayout->addWidget(label("Общие ресурсы", "section"), 1);
    serverButton_ = button("Запустить сервер", "primary");
    serverHeaderLayout->addWidget(serverButton_);
    serverLayout->addLayout(serverHeaderLayout);
    resources_ = new QListWidget;
    resources_->setMaximumHeight(105);
    resources_->addItems(settings_.value("server/paths").toStringList());
    serverLayout->addWidget(resources_);

    QHBoxLayout *resourceButtonsLayout = new QHBoxLayout;
    addFolder_ = button("+ Каталог");
    addFiles_ = button("+ Файлы");
    remove_ = button("Убрать из списка");
    resourceButtonsLayout->addWidget(addFolder_);
    resourceButtonsLayout->addWidget(addFiles_);
    resourceButtonsLayout->addWidget(remove_);
    resourceButtonsLayout->addStretch();
    serverLayout->addLayout(resourceButtonsLayout);

    QHBoxLayout *serverPasswordLayout = new QHBoxLayout;
    serverPasswordLayout->addWidget(label("Пароль сеанса", "muted"));
    passwordView_ = new QLineEdit;
    passwordView_->setPlaceholderText("Введите пароль или сгенерируйте");
    serverPasswordLayout->addWidget(passwordView_, 1);
    generatePasswordButton_ = button("Сгенерировать");
    serverPasswordLayout->addWidget(generatePasswordButton_);
    copyPasswordButton_ = button("Копировать");
    serverPasswordLayout->addWidget(copyPasswordButton_);
    serverLayout->addLayout(serverPasswordLayout);
    pages_->addWidget(serverCard);


    QFrame *clientCard = card();

    QVBoxLayout *clientLayout = new QVBoxLayout(clientCard);
    clientLayout->setContentsMargins(18, 16, 18, 16);
    clientLayout->setSpacing(12);

    QHBoxLayout *clientHeaderLayout = new QHBoxLayout;
    clientHeaderLayout->addWidget(label("Подключение к серверу", "section"), 1);
    connectButton_ = button("Подключиться", "purple");
    clientHeaderLayout->addWidget(connectButton_);
    clientLayout->addLayout(clientHeaderLayout);

    QHBoxLayout *clientPasswordLayout = new QHBoxLayout;
    clientPasswordLayout->addWidget(label("Пароль сервера", "muted"));
    passwordInput_ = new QLineEdit;
    passwordInput_->setEchoMode(QLineEdit::Password);
    passwordInput_->setPlaceholderText("Введите пароль из окна сервера");
    clientPasswordLayout->addWidget(passwordInput_, 1);
    showPasswordBox_ = new QCheckBox("Показать");
    clientPasswordLayout->addWidget(showPasswordBox_);
    clientLayout->addLayout(clientPasswordLayout);
    clientLayout->addWidget(label("КАТАЛОГ НА ЭТОМ КОМПЬЮТЕРЕ", "eyebrow"));

    QHBoxLayout *destinationLayout = new QHBoxLayout;
    destination_ = new QLineEdit(settings_.value("client/destination").toString());
    destination_->setPlaceholderText("Выберите каталог для синхронизации");
    destinationLayout->addWidget(destination_, 1);
    chooseDestination_ = button("Обзор…");
    destinationLayout->addWidget(chooseDestination_);
    clientLayout->addLayout(destinationLayout);

    QLabel *connectionHintLabel = label("Передача по TCP без шифрования. Используйте доверенную сеть или VPN.", "muted");
    connectionHintLabel->setWordWrap(true);
    clientLayout->addWidget(connectionHintLabel);
    pages_->addWidget(clientCard);


    QFrame *fileCard = card();
    fileCard->setMinimumHeight(340);

    QVBoxLayout *fileLayout = new QVBoxLayout(fileCard);
    fileLayout->setContentsMargins(16, 14, 16, 14);
    fileLayout->setSpacing(10);

    QHBoxLayout *fileHeaderLayout = new QHBoxLayout;
    fileHeaderLayout->addWidget(label("Состояние файлов", "section"), 1);
    showAllFilesBox_ = new QCheckBox("Показать полный список");
    showAllFilesBox_->setChecked(false);
    fileHeaderLayout->addWidget(showAllFilesBox_);
    counter_ = label("0 объектов", "muted");
    fileHeaderLayout->addWidget(counter_);
    fileLayout->addLayout(fileHeaderLayout);
    files_ = new QTreeWidget;
    files_->setHeaderLabels({"Файл / каталог", "Размер", "Состояние"});
    files_->setRootIsDecorated(false);
    files_->setAlternatingRowColors(true);
    files_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    files_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    files_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    files_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    files_->setMinimumHeight(155);
    fileLayout->addWidget(files_, 1);

    QHBoxLayout *fileActionsLayout = new QHBoxLayout;
    activity_ = label("Подключитесь, чтобы загрузить список файлов", "muted");
    activity_->setWordWrap(true);
    fileActionsLayout->addWidget(activity_, 1);
    syncButton_ = button("⇄  Синхронизировать", "primary");
    syncButton_->setEnabled(false);
    fileActionsLayout->addWidget(syncButton_);
    fileLayout->addLayout(fileActionsLayout);
    progressBar_ = new QProgressBar;
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    progressBar_->setTextVisible(false);
    fileLayout->addWidget(progressBar_);
    progressText_ = label("Ожидание операции", "muted");
    fileLayout->addWidget(progressText_);
    contentLayout->addWidget(fileCard, 1);

    QFrame *logCard = card();

    QVBoxLayout *journalLayout = new QVBoxLayout(logCard);
    journalLayout->setContentsMargins(14, 10, 14, 12);

    QHBoxLayout *journalHeaderLayout = new QHBoxLayout;
    journalHeaderLayout->addWidget(label("Журнал событий", "section"), 1);
    clearJournalButton_ = button("Очистить");
    journalHeaderLayout->addWidget(clearJournalButton_);
    journalLayout->addLayout(journalHeaderLayout);
    journal_ = new QPlainTextEdit;
    journal_->setReadOnly(true);
    journal_->setMaximumBlockCount(1000);
    journal_->setFixedHeight(85);
    journalLayout->addWidget(journal_);
    contentLayout->addWidget(logCard);
}

void MainWindow::createTray() {
    tray_ = new QSystemTrayIcon(makeIcon(QColor("#8e78cf")), this);
    setWindowIcon(tray_->icon());
    QMenu *menu = new QMenu(this);
    menu->addAction("Открыть SynchronizeRU", this, [this] {
        showNormal();
        activateWindow();
        raise();
    });
    menu->addAction("Синхронизировать", this, [this] {
        syncButton_->click();
    });
    menu->addSeparator();
    menu->addAction("Выход", this, [this] {
        quitting_ = true;
        close();
    });
    tray_->setContextMenu(menu);
    tray_->setToolTip("SynchronizeRU");
    if (QSystemTrayIcon::isSystemTrayAvailable()) { tray_->show(); }
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::DoubleClick || r == QSystemTrayIcon::Trigger) {
            showNormal();
            raise();
            activateWindow();
        }
    });
}

void MainWindow::bind() {
    connect(showAllFilesBox_, &QCheckBox::toggled, this, [this](const bool) {
        updateFileList();
    });
    connect(exitButton_, &QPushButton::clicked, this, [this] {
        quitting_ = true;
        close();
    });
    connect(navigation_, &QListWidget::currentRowChanged, this, &MainWindow::setMode);
    connect(settingsButton_, &QPushButton::clicked, this, &MainWindow::connectionSettings);
    connect(serverButton_, &QPushButton::clicked, this, &MainWindow::toggleServer);
    connect(connectButton_, &QPushButton::clicked, this, &MainWindow::toggleClient);
    connect(syncButton_, &QPushButton::clicked, this, [this] {
        busy_ = true;
        engineReady_ = false;
        updateSyncButton();
        connectButton_->setEnabled(false);
        QMetaObject::invokeMethod(engine_, &Engine::synchronize, Qt::QueuedConnection);
    });
    connect(copyPasswordButton_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(passwordView_->text());
    });
    connect(generatePasswordButton_, &QPushButton::clicked, this, [this] {
        passwordView_->setText(generateServerPassword());
    });
    connect(showPasswordBox_, &QCheckBox::toggled, this, [this](bool on) {
        passwordInput_->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    connect(clearJournalButton_, &QPushButton::clicked, journal_, &QPlainTextEdit::clear);
    connect(addFolder_, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getExistingDirectory(this, "Выберите общий каталог");
        if (!p.isEmpty() && resources_->findItems(p, Qt::MatchExactly).isEmpty()) { resources_->addItem(p); }
    });
    connect(addFiles_, &QPushButton::clicked, this, [this] {
        for (const auto &p : QFileDialog::getOpenFileNames(this, "Выберите общие файлы")) {
            if (resources_->findItems(p, Qt::MatchExactly).isEmpty()) { resources_->addItem(p); }
        }
    });
    connect(remove_, &QPushButton::clicked, this, [this] {
        qDeleteAll(resources_->selectedItems());
    });
    connect(chooseDestination_, &QPushButton::clicked, this, [this] {
        QString p = QFileDialog::getExistingDirectory(this, "Каталог клиента", destination_->text());
        if (!p.isEmpty()) { destination_->setText(p); }
    });

    connect(engine_, &Engine::log, this, &MainWindow::appendLog);
    connect(engine_, &Engine::error, this, [this](const QString &s) {
        engineReady_ = false;
        appendLog("Ошибка: " + s);
        activity_->setText(s);
        setIndicator("●  Ошибка", "#f49ba6");
        busy_ = false;
        connectButton_->setEnabled(true);
        updateSyncButton();
        serverButton_->setEnabled(true);
        navigation_->setEnabled(!running_ && !connected_);
        settingsButton_->setEnabled(!running_ && !connected_);
        resources_->setEnabled(!running_);
        addFolder_->setEnabled(!running_);
        addFiles_->setEnabled(!running_);
        remove_->setEnabled(!running_);
        passwordView_->setReadOnly(running_);
        generatePasswordButton_->setEnabled(!running_);
        destination_->setEnabled(!connected_);
        chooseDestination_->setEnabled(!connected_);
        passwordInput_->setEnabled(!connected_);
        notify(s);
    });
    connect(engine_, &Engine::status, activity_, &QLabel::setText);
    connect(engine_, &Engine::serverActive, this, [this](bool on, int port) {
        running_ = on;
        serverButton_->setEnabled(true);
        serverButton_->setText(on ? "Остановить сервер" : "Запустить сервер");
        navigation_->setEnabled(!on);
        settingsButton_->setEnabled(!on);
        resources_->setEnabled(!on);
        addFolder_->setEnabled(!on);
        addFiles_->setEnabled(!on);
        remove_->setEnabled(!on);
        passwordView_->setReadOnly(on);
        generatePasswordButton_->setEnabled(!on);
        setIndicator(on ? "●  Сервер запущен" : "○  Сервер выключен", on ? "#70ddc8" : "#a9b5cb");
        if (on) {
            endpoint_->setText(QStringLiteral("%1:%2").arg(serverAddress_).arg(port));
            activity_->setText("Ожидание подключения клиентов");
        }
    });
    connect(engine_, &Engine::clientActive, this, [this](bool on) {
        connected_ = on;
        connectButton_->setText(on ? "Отключиться" : "Подключиться");
        connectButton_->setEnabled(true);
        navigation_->setEnabled(!on);
        settingsButton_->setEnabled(!on);
        destination_->setEnabled(!on);
        chooseDestination_->setEnabled(!on);
        passwordInput_->setEnabled(!on);
        if (!on) {
            engineReady_ = false;
            busy_ = false;
            syncButton_->setEnabled(false);
            setIndicator("○  Не подключено", "#a9b5cb");
            if (QDialog *d = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                if (d->objectName() == "deletionConfirmation") { d->reject(); }
            }
        }
    });
    connect(engine_, &Engine::clientConnecting, this, [this] {
        engineReady_ = false;
        updateSyncButton();
        navigation_->setEnabled(false);
        settingsButton_->setEnabled(false);
        connectButton_->setEnabled(false);
        destination_->setEnabled(false);
        chooseDestination_->setEnabled(false);
        passwordInput_->setEnabled(false);
    });
    connect(engine_, &Engine::syncReadyChanged, this, [this](const bool ready) {
        engineReady_ = ready;
        updateSyncButton();
    });
    connect(engine_, &Engine::inventory, this, [this](const QVariantList &entries, bool needsSync) {
        fileEntries_ = entries;
        serverFileList_ = false;
        updateFileList();
        dirty_ = needsSync;
        setIndicator(dirty_ ? "●  Есть изменения" : "●  Синхронизировано", dirty_ ? "#e9bd7a" : "#70ddc8");
        updateSyncButton();
        if (!busy_) { activity_->setText(dirty_ ? "Обнаружены различия. Готово к синхронизации." : "Файлы на клиенте и сервере совпадают."); }
    });
    connect(engine_, &Engine::serverInventory, this, [this](const QVariantList &entries) {
        fileEntries_ = entries;
        serverFileList_ = true;
        updateFileList();
    });
    connect(engine_, &Engine::progress, this, [this](qint64 bytes, int done, int total) {
        progressBar_->setValue(total ? done * 100 / total : 100);
        progressText_->setText(QStringLiteral("%1 / %2 операций   •   Передано %3").arg(done).arg(total).arg(QLocale().formattedDataSize(bytes)));
    });
    connect(engine_, &Engine::syncFinished, this, [this](bool ok) {
        busy_ = false;
        updateSyncButton();
        connectButton_->setEnabled(true);
        if (ok) {
            progressBar_->setValue(100);
            notify("Синхронизация завершена");
        }
    });
    connect(engine_, &Engine::deletionsRequired, this, &MainWindow::showDeletions);
    connect(engine_, &Engine::changed, this, [this](const QString &s) {
        appendLog(s);
        if (running_) { setIndicator("●  Файлы изменены", "#e9bd7a"); }
        if (navigation_->currentRow() == 1) { notify(s); }
    });
}

void MainWindow::updateSyncButton() {
    syncButton_->setEnabled(connected_ && engineReady_ && !busy_ && !running_ && navigation_->currentRow() == 1);
}

void MainWindow::updateFileList() {
    files_->clear();
    int changedCount = 0;
    int visibleCount = 0;

    for (const QVariant &value : fileEntries_) {
        const QVariantMap entry = value.toMap();
        const bool same = entry.value("same").toBool();
        if (!same) { ++changedCount; }
        if (same && !showAllFilesBox_->isChecked()) { continue; }

        QTreeWidgetItem *item = new QTreeWidgetItem(files_);
        item->setText(0, (entry.value("dir").toBool() ? "▸  " : "    ") + entry.value("path").toString());
        item->setText(1, entry.value("dir").toBool() ? "—" : QLocale().formattedDataSize(entry.value("size").toLongLong()));
        item->setText(2, entry.value("state").toString());
        item->setForeground(2, QColor(!same ? "#e9bd7a" : (serverFileList_ ? "#a89ae9" : "#70ddc8")));
        ++visibleCount;
    }

    counter_->setText(QStringLiteral("Показано: %1 / %2  •  изменений: %3").arg(visibleCount).arg(fileEntries_.size()).arg(changedCount));
}

MainWindow::~MainWindow() {
    tray_->hide();
    QMetaObject::invokeMethod(
            engine_,
            [this] {
                delete engine_;
                engine_ = nullptr;
            },
            Qt::BlockingQueuedConnection);
    worker_.quit();
    worker_.wait();
}

void MainWindow::setMode(const int index) {
    fileEntries_.clear();
    updateFileList();
    pages_->setCurrentIndex(index);
    title_->setText(index == 0 ? "Сервер синхронизации" : "Клиент синхронизации");
    subtitle_->setText(index == 0 ? "Выберите ресурсы и предоставьте доступ вашей команде."
                                  : "Подключите рабочую папку и поддерживайте файлы в актуальном состоянии.");
    endpoint_->setText(QStringLiteral("%1:%2").arg(index == 0 ? serverAddress_ : clientHost_).arg(index == 0 ? serverPort_ : clientPort_));
    syncButton_->setVisible(index == 1);
    activity_->setText(index == 0 ? "Добавьте файлы или каталоги и запустите сервер." : "Подключитесь, чтобы загрузить список файлов.");
    setIndicator(index == 0 ? "○  Сервер выключен" : "○  Не подключено", "#a9b5cb");
}

void MainWindow::connectionSettings() {
    const bool isServer = navigation_->currentRow() == 0;
    QDialog dialog(this);
    dialog.setWindowTitle("Настройки подключения");
    dialog.setMinimumWidth(450);
    QVBoxLayout *mainLayout = new QVBoxLayout(&dialog);
    mainLayout->setContentsMargins(24, 24, 24, 24);
    mainLayout->setSpacing(16);
    mainLayout->addWidget(label("Сетевое подключение", "title"));
    QFormLayout *form = new QFormLayout;
    QLineEdit *addressEdit = new QLineEdit(isServer ? serverAddress_ : clientHost_);
    QSpinBox *portBox = new QSpinBox;
    portBox->setRange(1, 65535);
    portBox->setValue(isServer ? serverPort_ : clientPort_);
    form->addRow(isServer ? "Локальный IP:" : "IP / имя сервера:", addressEdit);
    form->addRow("TCP-порт:", portBox);
    mainLayout->addLayout(form);
    QLabel *hintLabel = label(isServer ? "0.0.0.0 — слушать все IPv4-интерфейсы.\nКлиентам сообщите адрес ПК в локальной сети."
                                       : "На сервере и клиенте должен быть указан один TCP-порт.",
                              "muted");
    hintLabel->setWordWrap(true);
    mainLayout->addWidget(hintLabel);
    QDialogButtonBox *buttonBox = new QDialogButtonBox;
    buttonBox->addButton("Сохранить", QDialogButtonBox::AcceptRole);
    buttonBox->addButton("Отмена", QDialogButtonBox::RejectRole);
    mainLayout->addWidget(buttonBox);
    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted) {
        if (isServer) {
            serverAddress_ = addressEdit->text().trimmed();
            serverPort_ = portBox->value();
            settings_.setValue("server/address", serverAddress_);
            settings_.setValue("server/port", serverPort_);
        } else {
            clientHost_ = addressEdit->text().trimmed();
            clientPort_ = portBox->value();
            settings_.setValue("client/host", clientHost_);
            settings_.setValue("client/port", clientPort_);
        }
        setMode(navigation_->currentRow());
    }
}

void MainWindow::toggleServer() {
    serverButton_->setEnabled(false);
    if (running_) {
        QMetaObject::invokeMethod(engine_, &Engine::stopServer, Qt::QueuedConnection);
        return;
    }
    navigation_->setEnabled(false);
    settingsButton_->setEnabled(false);
    resources_->setEnabled(false);
    addFolder_->setEnabled(false);
    addFiles_->setEnabled(false);
    remove_->setEnabled(false);
    QStringList paths;
    for (int i = 0; i < resources_->count(); ++i) {
        paths.append(resources_->item(i)->text());
    }
    settings_.setValue("server/paths", paths);
    const QString pwd = passwordView_->text().isEmpty() ? generateServerPassword() : passwordView_->text();
    passwordView_->setText(pwd);
    passwordView_->setReadOnly(true);
    generatePasswordButton_->setEnabled(false);
    const QString addr = serverAddress_, id = serverUuid_;
    const int port = serverPort_;
    QMetaObject::invokeMethod(
            engine_,
            [this, addr, port, pwd, paths, id] {
                engine_->startServer(addr, port, pwd, paths, id);
            },
            Qt::QueuedConnection);
}

void MainWindow::toggleClient() {
    if (connected_) {
        QMetaObject::invokeMethod(engine_, &Engine::disconnectClient, Qt::QueuedConnection);
        return;
    }
    const QString host = clientHost_, pwd = passwordInput_->text(), dest = destination_->text().trimmed();
    const int port = clientPort_;
    settings_.setValue("client/destination", dest);
    connectButton_->setEnabled(false);
    QMetaObject::invokeMethod(
            engine_,
            [this, host, port, pwd, dest] {
                engine_->connectClient(host, port, pwd, dest);
            },
            Qt::QueuedConnection);
}

void MainWindow::showDeletions(const QStringList &paths) {
    QDialog dialog(this);
    dialog.setObjectName("deletionConfirmation");
    dialog.setWindowTitle("Подтверждение удалений");
    dialog.resize(820, 530);
    QVBoxLayout *mainLayout = new QVBoxLayout(&dialog);
    mainLayout->setContentsMargins(26, 24, 26, 24);
    mainLayout->setSpacing(14);
    mainLayout->addWidget(label("ТРЕБУЕТСЯ ВАШЕ РЕШЕНИЕ", "eyebrow"));
    mainLayout->addWidget(label("Обнаружены удалённые файлы", "title"));
    QLabel *descriptionLabel =
            label("После последней успешной синхронизации часть файлов или каталогов была удалена.\nПродолжить и применить перечисленные действия?", "muted");
    descriptionLabel->setWordWrap(true);
    mainLayout->addWidget(descriptionLabel);
    QPlainTextEdit *deletedFilesView = new QPlainTextEdit;
    deletedFilesView->setObjectName("deletionList");
    deletedFilesView->setReadOnly(true);
    deletedFilesView->setPlainText(paths.join("\n\n"));
    mainLayout->addWidget(deletedFilesView, 1);
    QLabel *hintLabel =
            label("До подтверждения файлы не изменяются. Удаляемые копии будут перенесены в .qtsync-trash в корне ресурса.\n«Отмена» полностью отменяет "
                  "текущий запуск синхронизации.",
                  "muted");
    hintLabel->setWordWrap(true);
    mainLayout->addWidget(hintLabel);
    QHBoxLayout *buttonsLayout = new QHBoxLayout;
    buttonsLayout->addWidget(label(QStringLiteral("Записей: %1").arg(paths.size()), "muted"));
    buttonsLayout->addStretch();
    QPushButton *cancelButton = button("Отмена");
    QPushButton *continueButton = button("Продолжить", "danger");
    buttonsLayout->addWidget(cancelButton);
    buttonsLayout->addWidget(continueButton);
    mainLayout->addLayout(buttonsLayout);
    cancelButton->setDefault(true);
    continueButton->setAutoDefault(false);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(continueButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    const bool continueSynchronization = dialog.exec() == QDialog::Accepted;
    QMetaObject::invokeMethod(
            engine_,
            [this, continueSynchronization] {
                engine_->confirmDeletions(continueSynchronization);
            },
            Qt::QueuedConnection);
}

void MainWindow::setIndicator(const QString &text, const QString &color) {
    badge_->setText(text);
    badge_->setStyleSheet(
            QString("color:%1;background:#252e3d;border:1px solid #3b465b;border-radius:14px;padding:8px 13px;font-size:11px;font-weight:600;").arg(color));
    tray_->setIcon(makeIcon(QColor(color)));
    tray_->setToolTip("SynchronizeRU — " + text);
}

QIcon MainWindow::makeIcon(const QColor &color) const {
    return applicationIcon(color);
}

QIcon applicationIcon(const QColor &color) {
    QPixmap p(64, 64);
    p.fill(Qt::transparent);
    QPainter painter(&p);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor("#202636"));
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(1, 1, 62, 62, 15, 15);
    QPen pen(color, 6, Qt::SolidLine, Qt::RoundCap);
    painter.setPen(pen);
    painter.drawArc(QRect(14, 14, 36, 36), 25 * 16, 125 * 16);
    painter.drawArc(QRect(14, 14, 36, 36), 205 * 16, 125 * 16);
    painter.drawLine(18, 17, 18, 28);
    painter.drawLine(18, 17, 29, 17);
    painter.drawLine(46, 47, 35, 47);
    painter.drawLine(46, 47, 46, 36);
    return QIcon(p);
}

void MainWindow::appendLog(const QString &s) {
    journal_->appendPlainText(QTime::currentTime().toString("HH:mm:ss") + "  " + s);
}

void MainWindow::notify(const QString &s) {
    if (tray_->isVisible()) { tray_->showMessage("SynchronizeRU", s, QSystemTrayIcon::Information, 5000); }
}

void MainWindow::closeEvent(QCloseEvent *e) {
    if (!quitting_ && tray_->isVisible()) {
        hide();
        e->ignore();
    } else {
        e->accept();
    }
}
