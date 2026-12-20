#include "mainwindow.h"
#include "gamedialog.h"

#include <QCalendarWidget>
#include <QAbstractItemView>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QStandardPaths>
#include <QDateTime>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QIcon>
#include <QPixmap>
#include <QTabWidget>
#include "teamutils.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QInputDialog>
#include <QSet>
#include <QFile>
#include <QTextStream>
#include <QRegularExpression>
#include <QPainter>
#include <QTextCharFormat>
#include <QScrollArea>
#include <QFrame>
#include <QEvent>
#include <QMouseEvent>
#include <QVariant>
#include <QFont>
#include <QSpacerItem>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QComboBox>
#include <QSpinBox>
#include <QListWidget>
#include <QListView>
#include <QColor>
#include <QUuid>
#include <QTextEdit>
#include <QDateEdit>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QPixmap>
#include <QGroupBox>

static QString unescapeIcs(QString s)
{
    s.replace("\\n", "\n");
    s.replace("\\N", "\n");
    s.replace("\\,", ",");
    s.replace("\\;", ";");
    s.replace("\\\\", "\\");
    return s;
}

static QStringList unfoldIcs(const QString &raw)
{
    QStringList out;
    for (const QString &line : raw.split('\n')) {
        QString l = line;
        if (l.endsWith('\r')) l.chop(1);
        if (!out.isEmpty() && (l.startsWith(' ') || l.startsWith('\t')))
            out.last() += l.mid(1);
        else
            out << l;
    }
    return out;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    resize(1280, 820);
    setMinimumSize(980, 680);
    setupDatabase();
    setupUi();

    const QString besideExe = QCoreApplication::applicationDirPath() + "/lokomotiv.ics";
    if (QFile::exists(besideExe))
        loadCalendar(besideExe);
    else
        loadAllGames();

    displayedMonth = QDate::currentDate().addDays(0);
    displayedMonth = QDate(displayedMonth.year(), displayedMonth.month(), 1);
    rebuildGameCards();
    refreshStats();
    updateDashboardSummary();
}

void MainWindow::setupDatabase()
{
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                       + "/lokomotiv.db");

    QDir().mkpath(QFileInfo(db.databaseName()).absolutePath());

    if (!db.open()) {
        QMessageBox::critical(this, "Ошибка БД",
                              "Не удалось открыть SQLite:\n" + db.lastError().text());
        return;
    }

    QSqlQuery q;
    if (!q.exec("PRAGMA foreign_keys = ON")) {
        QMessageBox::critical(this, "Ошибка БД", q.lastError().text());
        return;
    }

    const QStringList baseSql = {
        R"(CREATE TABLE IF NOT EXISTS players (
              id INTEGER PRIMARY KEY AUTOINCREMENT,
              name TEXT NOT NULL,
              team TEXT NOT NULL DEFAULT 'Локомотив'
           ))",
        R"(CREATE TABLE IF NOT EXISTS games (
              id INTEGER PRIMARY KEY AUTOINCREMENT,
              uid TEXT UNIQUE,
              home TEXT NOT NULL,
              away TEXT NOT NULL,
              game_date TEXT NOT NULL,
              game_time TEXT,
              venue TEXT,
              home_score INTEGER,
              away_score INTEGER,
              stats_entered INTEGER NOT NULL DEFAULT 0
           ))",
        R"(CREATE TABLE IF NOT EXISTS game_events (
              id INTEGER PRIMARY KEY AUTOINCREMENT,
              game_id INTEGER NOT NULL,
              player_id INTEGER NOT NULL,
              event_type TEXT NOT NULL CHECK(event_type IN ('goal','assist')),
              event_group INTEGER NOT NULL DEFAULT 0,
              period INTEGER NOT NULL DEFAULT 1,
              event_time_seconds INTEGER NOT NULL DEFAULT 0,
              manpower TEXT NOT NULL DEFAULT 'even',
              FOREIGN KEY(game_id) REFERENCES games(id) ON DELETE CASCADE,
              FOREIGN KEY(player_id) REFERENCES players(id) ON DELETE CASCADE
           ))",
        R"(CREATE TABLE IF NOT EXISTS game_rosters (
              game_id INTEGER NOT NULL,
              team TEXT NOT NULL,
              player_id INTEGER NOT NULL,
              group_order INTEGER NOT NULL DEFAULT 0,
              player_order INTEGER NOT NULL DEFAULT 0,
              PRIMARY KEY(game_id, team, player_id),
              FOREIGN KEY(game_id) REFERENCES games(id) ON DELETE CASCADE,
              FOREIGN KEY(player_id) REFERENCES players(id) ON DELETE CASCADE
           ))",
        R"(CREATE TABLE IF NOT EXISTS shootouts (
              game_id INTEGER PRIMARY KEY,
              team TEXT NOT NULL,
              player_id INTEGER NOT NULL,
              FOREIGN KEY(game_id) REFERENCES games(id) ON DELETE CASCADE,
              FOREIGN KEY(player_id) REFERENCES players(id) ON DELETE CASCADE
           ))"
    };

    for (const QString &statement : baseSql) {
        if (!q.exec(statement)) {
            QMessageBox::critical(this, "Ошибка БД",
                                  "Не удалось создать структуру базы:\n" + q.lastError().text());
            return;
        }
    }

    // Schema migration v1. Keep legacy columns and player IDs intact.
    // Additive migration is intentionally used here: old match/event foreign keys remain valid.
    int schemaVersion = 0;
    if (q.exec("PRAGMA user_version") && q.next())
        schemaVersion = q.value(0).toInt();

    if (schemaVersion < 1) {
        if (!db.transaction()) {
            QMessageBox::critical(this, "Ошибка БД",
                                  "Не удалось начать миграцию: " + db.lastError().text());
            return;
        }

        auto hasColumn = [](const QString &table, const QString &column) {
            QSqlQuery columns;
            if (!columns.exec("PRAGMA table_info(" + table + ")"))
                return false;
            while (columns.next())
                if (columns.value(1).toString() == column)
                    return true;
            return false;
        };

        const QList<QPair<QString, QString>> columnsToAdd = {
            {"players", "team TEXT NOT NULL DEFAULT 'Локомотив'"},
            {"players", "number INTEGER"},
            {"players", "position TEXT"},
            {"players", "first_name TEXT"},
            {"players", "last_name TEXT"},
            {"players", "birth_date TEXT"},
            {"players", "height_cm INTEGER"},
            {"players", "weight_kg INTEGER"},
            {"players", "handedness TEXT"},
            {"players", "photo_path TEXT"},
            {"players", "is_active INTEGER NOT NULL DEFAULT 1"},
            {"players", "notes TEXT"},
            {"game_events", "event_group INTEGER NOT NULL DEFAULT 0"},
            {"game_events", "period INTEGER NOT NULL DEFAULT 1"},
            {"game_events", "event_time_seconds INTEGER NOT NULL DEFAULT 0"},
            {"game_events", "manpower TEXT NOT NULL DEFAULT 'even'"}
        };

        bool migrationOk = true;
        for (const auto &column : columnsToAdd) {
            const QString table = column.first;
            const QString definition = column.second;
            const QString columnName = definition.section(' ', 0, 0);
            if (hasColumn(table, columnName))
                continue;
            if (!q.exec(QString("ALTER TABLE %1 ADD COLUMN %2").arg(table, definition))) {
                migrationOk = false;
                break;
            }
        }

        if (migrationOk)
            migrationOk = q.exec("PRAGMA user_version = 1");

        if (!migrationOk) {
            const QString error = q.lastError().text();
            db.rollback();
            QMessageBox::critical(this, "Ошибка миграции БД",
                                  "Миграция схемы v1 отменена. Исходные данные не должны быть затронуты.\n\n"
                                  + error);
            return;
        }

        if (!db.commit()) {
            const QString error = db.lastError().text();
            db.rollback();
            QMessageBox::critical(this, "Ошибка миграции БД",
                                  "Не удалось зафиксировать миграцию:\n" + error);
            return;
        }
    }
}

void MainWindow::setupUi()
{
    auto *tabs = new QTabWidget(this);
    setCentralWidget(tabs);

    // ------------------------------------------------------------------
    // MATCH CARD CALENDAR
    // ------------------------------------------------------------------
    auto *calendarPage = new QWidget;
    calendarPage->setObjectName("calendarPage");
    calendarPage->setStyleSheet(R"(
        QWidget#calendarPage { background: #17191c; }
        QLabel { color: #e8eaed; }
        QPushButton#navButton {
            background: #25282d; color: #f2f3f5; border: 1px solid #3b3f45;
            border-radius: 18px; padding: 7px 16px; font-weight: 600;
        }
        QPushButton#navButton:hover { background: #30343a; }
        QPushButton#todayButton {
            background: transparent; color: #aeb5bf; border: none; padding: 7px 12px;
        }
        QPushButton#todayButton:hover { color: white; }
        QScrollArea { border: none; background: transparent; }
        QFrame#metricBox {
            background: #202328; border: 1px solid #30343a; border-radius: 14px;
        }
        QLabel#metricCaption { color: #858c96; font-size: 9px; font-weight: 700; letter-spacing: 1px; }
        QLabel#metricValue { color: #f4f5f6; font-size: 21px; font-weight: 800; }
    )");

    auto *root = new QVBoxLayout(calendarPage);
    root->setContentsMargins(18, 14, 18, 18);
    root->setSpacing(12);

    auto *top = new QHBoxLayout;
    seasonLabel = new QLabel("<b>ЛОКОМОТИВ</b>  •  КАЛЕНДАРЬ");
    seasonLabel->setStyleSheet("font-size: 20px; color: white;");

    auto *prevBtn = new QPushButton("‹");
    prevBtn->setObjectName("navButton");
    prevBtn->setFixedWidth(46);
    auto *nextBtn = new QPushButton("›");
    nextBtn->setObjectName("navButton");
    nextBtn->setFixedWidth(46);
    auto *todayBtn = new QPushButton("Сегодня");
    todayBtn->setObjectName("todayButton");

    monthLabel = new QLabel;
    monthLabel->setAlignment(Qt::AlignCenter);
    monthLabel->setStyleSheet("font-size: 21px; font-weight: 700; color: white;");

    auto *importBtn = new QPushButton("Импорт календаря");
    auto *addPlayerBtn = new QPushButton("Игроки");
    importBtn->setObjectName("navButton");
    addPlayerBtn->setObjectName("navButton");

    top->addWidget(seasonLabel);
    top->addStretch();
    top->addWidget(prevBtn);
    top->addWidget(monthLabel, 0, Qt::AlignCenter);
    top->addWidget(nextBtn);
    top->addWidget(todayBtn);
    top->addSpacing(12);
    top->addWidget(importBtn);
    top->addWidget(addPlayerBtn);
    root->addLayout(top);

    // Season dashboard
    auto *dashboard = new QHBoxLayout;
    dashboard->setSpacing(10);

    auto makeMetric = [](const QString &caption, QLabel *&valueLabel) {
        auto *box = new QFrame;
        box->setObjectName("metricBox");
        box->setMinimumHeight(62);
        auto *lay = new QVBoxLayout(box);
        lay->setContentsMargins(14, 8, 14, 8);
        lay->setSpacing(0);
        auto *cap = new QLabel(caption);
        cap->setObjectName("metricCaption");
        valueLabel = new QLabel("—");
        valueLabel->setObjectName("metricValue");
        lay->addWidget(cap);
        lay->addWidget(valueLabel);
        return box;
    };

    dashboard->addWidget(makeMetric("ИГРЫ", gamesCountLabel));
    dashboard->addWidget(makeMetric("ПОБЕДЫ", winsLabel));
    dashboard->addWidget(makeMetric("ПОРАЖЕНИЯ", lossesLabel));
    dashboard->addWidget(makeMetric("ЗАБИТО", goalsLabel));
    dashboard->addWidget(makeMetric("ПРОПУЩЕНО", concededLabel));
    dashboard->addWidget(makeMetric("РАЗНИЦА", diffLabel));
    root->addLayout(dashboard);

    auto *hint = new QLabel("Нажми на карточку матча, чтобы открыть протокол");
    hint->setStyleSheet("color: #8f969f; font-size: 12px; padding-left: 3px;");
    root->addWidget(hint);

    gamesScroll = new QScrollArea;
    gamesScroll->setWidgetResizable(true);
    gamesScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    gamesContainer = new QWidget;
    gamesContainer->setStyleSheet("background: transparent;");
    gamesGrid = new QGridLayout(gamesContainer);
    gamesGrid->setContentsMargins(4, 4, 4, 20);
    gamesGrid->setHorizontalSpacing(14);
    gamesGrid->setVerticalSpacing(14);
    gamesScroll->setWidget(gamesContainer);
    root->addWidget(gamesScroll, 1);

    auto *bottom = new QHBoxLayout;
    auto *addStatsBtn = new QPushButton("Внести статистику");
    auto *editBtn = new QPushButton("Изменить");
    auto *deleteBtn = new QPushButton("Удалить");
    addStatsBtn->setObjectName("navButton");
    editBtn->setObjectName("navButton");
    deleteBtn->setObjectName("navButton");
    bottom->addWidget(addStatsBtn);
    bottom->addWidget(editBtn);
    bottom->addWidget(deleteBtn);
    bottom->addStretch();
    selectedDateLabel = new QLabel;
    bottom->addWidget(selectedDateLabel);
    root->addLayout(bottom);

    tabs->addTab(calendarPage, "Календарь");

    // ------------------------------------------------------------------
    // STATISTICS
    // ------------------------------------------------------------------
    auto *statsPage = new QWidget;
    auto *statsLayout = new QVBoxLayout(statsPage);
    auto *statsTitle = new QLabel(
        "<h2>Статистика Локомотива</h2>"
        "<p>В таблицу попадают только игроки Локомотива.</p>");
    statsLayout->addWidget(statsTitle);

    statsTable = new QTableWidget;
    statsTable->setColumnCount(5);
    statsTable->setHorizontalHeaderLabels({"Игрок", "Игр", "Голы", "Передачи", "Очки"});
    statsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    statsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    statsTable->horizontalHeader()->setStretchLastSection(true);
    statsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    statsTable->setSortingEnabled(true);
    statsLayout->addWidget(statsTable);
    tabs->addTab(statsPage, "Статистика");

    connect(prevBtn, &QPushButton::clicked, this, &MainWindow::previousMonth);
    connect(nextBtn, &QPushButton::clicked, this, &MainWindow::nextMonth);
    connect(todayBtn, &QPushButton::clicked, this, &MainWindow::goToday);
    connect(addStatsBtn, &QPushButton::clicked, this, &MainWindow::addGameStats);
    connect(editBtn, &QPushButton::clicked, this, &MainWindow::editSelectedGame);
    connect(deleteBtn, &QPushButton::clicked, this, &MainWindow::deleteSelectedGame);
    connect(importBtn, &QPushButton::clicked, this, &MainWindow::importCalendar);
    connect(addPlayerBtn, &QPushButton::clicked, this, &MainWindow::addPlayer);

    // The old widgets are kept as nullptr-compatible members; cards are now the UI.
    calendar = nullptr;
    gamesTable = nullptr;

    loadPlayers();
    updateStatsHeader();
}

void MainWindow::loadCalendar(const QString &fileName)
{
    QFile f(fileName);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Календарь", "Не удалось открыть " + fileName);
        return;
    }

    const QString raw = QString::fromUtf8(f.readAll());
    const QStringList lines = unfoldIcs(raw);
    calendarGames.clear();

    CalendarGame g;
    bool inEvent = false;

    for (const QString &line : lines) {
        if (line == "BEGIN:VEVENT") {
            g = {};
            inEvent = true;
            continue;
        }
        if (line == "END:VEVENT") {
            if (inEvent && g.date.isValid() && !g.home.isEmpty() && !g.away.isEmpty())
                calendarGames.append(g);
            inEvent = false;
            continue;
        }
        if (!inEvent) continue;

        const int colon = line.indexOf(':');
        if (colon < 0) continue;
        const QString key = line.left(colon);
        const QString value = unescapeIcs(line.mid(colon + 1));

        if (key == "UID") {
            g.uid = value;
        } else if (key == "SUMMARY") {
            const QStringList parts = value.split(" - ");
            if (parts.size() >= 2) {
                g.home = parts.first().trimmed();
                g.away = parts.mid(1).join(" - ").trimmed();
            }
        } else if (key.startsWith("DTSTART")) {
            QString v = value;
            const bool utc = v.endsWith('Z');
            if (utc) v.chop(1);
            QDateTime dt = QDateTime::fromString(v, "yyyyMMdd'T'HHmmss");
            if (dt.isValid()) {
                // The supplied KHL calendar uses UTC (trailing Z).
                // Cards show Moscow time, as in the source UI.
                if (utc) dt = dt.addSecs(3 * 3600);
                g.date = dt.date();
                g.time = dt.time();
            }
        } else if (key == "LOCATION") {
            g.venue = value;
        }
    }

    insertCalendarGames();
    loadAllGames();
}

void MainWindow::insertCalendarGames()
{
    QSqlQuery q;
    q.prepare(R"(
        INSERT INTO games(uid, home, away, game_date, game_time, venue)
        VALUES(?,?,?,?,?,?)
        ON CONFLICT(uid) DO UPDATE SET
          home=excluded.home,
          away=excluded.away,
          game_date=excluded.game_date,
          game_time=excluded.game_time,
          venue=excluded.venue
    )");

    for (const auto &g : calendarGames) {
        q.addBindValue(g.uid);
        q.addBindValue(g.home);
        q.addBindValue(g.away);
        q.addBindValue(g.date.toString(Qt::ISODate));
        q.addBindValue(g.time.toString("HH:mm"));
        q.addBindValue(g.venue);
        if (!q.exec())
            qDebug() << q.lastError();
        q.finish();
    }
}

void MainWindow::markCalendarDates() {}

void MainWindow::onDateChanged(const QDate &date)
{
    displayedMonth = QDate(date.year(), date.month(), 1);
    rebuildGameCards();
}

QString MainWindow::monthTitle(const QDate &date) const
{
    static const QStringList months = {
        "ЯНВАРЬ", "ФЕВРАЛЬ", "МАРТ", "АПРЕЛЬ", "МАЙ", "ИЮНЬ",
        "ИЮЛЬ", "АВГУСТ", "СЕНТЯБРЬ", "ОКТЯБРЬ", "НОЯБРЬ", "ДЕКАБРЬ"
    };
    return QString("%1 %2").arg(months.value(date.month() - 1)).arg(date.year());
}

QString MainWindow::cityFromVenue(const QString &venue) const
{
    const int comma = venue.indexOf(',');
    if (comma > 0)
        return venue.left(comma).trimmed().toUpper();
    return venue.trimmed().toUpper();
}

QWidget *MainWindow::createGameCard(qint64 gameId,
                                    const QString &home,
                                    const QString &away,
                                    const QString &date,
                                    const QString &time,
                                    const QString &venue,
                                    const QVariant &homeScore,
                                    const QVariant &awayScore,
                                    int statsEntered)
{
    auto *card = new QFrame;
    card->setObjectName("gameCard");
    card->setProperty("gameId", gameId);
    card->installEventFilter(this);
    card->setCursor(Qt::PointingHandCursor);
    card->setMinimumHeight(250);
    card->setMaximumHeight(290);

    QString border = "#d5d7da";
    if (!homeScore.isNull() && !awayScore.isNull()) {
        const int hs = homeScore.toInt();
        const int as = awayScore.toInt();
        const bool lokHome = home == "Локомотив";
        const bool lokAway = away == "Локомотив";
        const int lokScore = lokHome ? hs : (lokAway ? as : -1);
        const int oppScore = lokHome ? as : (lokAway ? hs : -1);
        if (lokScore >= 0 && oppScore >= 0) {
            if (lokScore > oppScore) border = "#168b47";
            else if (lokScore < oppScore) border = "#c73a3a";
            else border = "#777d85";
        }
    } else if (home == "Локомотив" || away == "Локомотив") {
        border = "#174e7d";
    }

    card->setStyleSheet(QString(R"(
        QFrame#gameCard {
            background: #fbfbfc;
            border: 2px solid %1;
            border-radius: 24px;
        }
        QFrame#gameCard:hover {
            background: #ffffff;
            border-color: #174e7d;
        }
        QLabel { color: #20242a; background: transparent; border: none; }
        QLabel#gameTime { font-size: 15px; font-weight: 700; }
        QLabel#gameCity { color: #858b93; font-size: 12px; font-weight: 500; }
        QLabel#teamName { font-size: 11px; font-weight: 500; }
        QLabel#score { font-size: 22px; font-weight: 500; }
        QLabel#periods { color: #a0a5ab; font-size: 9px; }
        QLabel#status { color: #6f757c; font-size: 9px; }
    )").arg(border));

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(18, 15, 18, 14);
    layout->setSpacing(7);

    const QDate d = QDate::fromString(date, Qt::ISODate);
    QString topTime = time.isEmpty() ? "" : time + " МСК";
    auto *timeLabel = new QLabel(topTime);
    timeLabel->setObjectName("gameTime");
    auto *cityLabel = new QLabel(cityFromVenue(venue));
    cityLabel->setObjectName("gameCity");
    layout->addWidget(timeLabel);
    layout->addWidget(cityLabel);

    auto *match = new QHBoxLayout;
    match->setContentsMargins(0, 8, 0, 0);
    match->setSpacing(8);

    auto makeTeam = [](const QString &team, Qt::Alignment align) {
        auto *w = new QWidget;
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(4);
        auto *logo = new QLabel;
        logo->setFixedSize(64, 64);
        logo->setAlignment(Qt::AlignCenter);
        const QString path = teamLogoResource(team);
        if (!path.isEmpty())
            logo->setPixmap(QPixmap(path).scaled(58, 58, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        auto *name = new QLabel(team);
        name->setObjectName("teamName");
        name->setAlignment(align);
        l->addWidget(logo, 0, align);
        l->addWidget(name);
        return w;
    };

    auto *homeWidget = makeTeam(home, Qt::AlignLeft);
    auto *awayWidget = makeTeam(away, Qt::AlignRight);

    auto *scoreWrap = new QWidget;
    auto *scoreLayout = new QVBoxLayout(scoreWrap);
    scoreLayout->setContentsMargins(0, 0, 0, 0);
    scoreLayout->setSpacing(2);
    auto *score = new QLabel;
    score->setObjectName("score");
    score->setAlignment(Qt::AlignCenter);
    if (!homeScore.isNull() && !awayScore.isNull())
        score->setText(QString("%1  –  %2").arg(homeScore.toInt()).arg(awayScore.toInt()));
    else
        score->setText("—  –  —");
    scoreLayout->addStretch();
    scoreLayout->addWidget(score);
    scoreLayout->addStretch();

    match->addWidget(homeWidget, 1);
    match->addWidget(scoreWrap, 1);
    match->addWidget(awayWidget, 1);
    layout->addLayout(match);

    auto *periods = new QLabel;
    periods->setObjectName("periods");
    periods->setAlignment(Qt::AlignCenter);

    if (!homeScore.isNull() && !awayScore.isNull()) {
        QSqlQuery pq;
        pq.prepare("SELECT period, player_id FROM game_events WHERE game_id=? AND event_type='goal'");
        pq.addBindValue(gameId);
        QMap<int, QPair<int,int>> per;
        if (pq.exec()) {
            while (pq.next()) {
                const int p = pq.value(0).toInt();
                const qint64 pid = pq.value(1).toLongLong();
                QSqlQuery tq;
                tq.prepare("SELECT team FROM players WHERE id=?");
                tq.addBindValue(pid);
                QString team;
                if (tq.exec() && tq.next()) team = tq.value(0).toString();
                if (team == home) per[p].first++;
                else if (team == away) per[p].second++;
            }
        }
        QStringList ps;
        for (int p = 1; p <= 4; ++p) {
            if (per.contains(p)) ps << QString("%1:%2").arg(per[p].first).arg(per[p].second);
            else if (p <= 3) ps << "0:0";
        }
        periods->setText(ps.join("  "));
    } else {
        periods->setText(d.isValid() ? d.toString("dd.MM.yyyy") : "");
    }
    layout->addWidget(periods);

    bool shootout = false;
    {
        QSqlQuery sq;
        sq.prepare("SELECT 1 FROM shootouts WHERE game_id=? LIMIT 1");
        sq.addBindValue(gameId);
        shootout = sq.exec() && sq.next();
    }

    auto *status = new QLabel;
    status->setObjectName("status");
    status->setAlignment(Qt::AlignCenter);
    if (statsEntered)
        status->setText(shootout ? "ПРОТОКОЛ ВНЕСЁН  •  БУЛЛИТЫ" : "ПРОТОКОЛ ВНЕСЁН");
    else if (shootout)
        status->setText("ПО БУЛЛИТАМ");
    else if (!homeScore.isNull() && !awayScore.isNull())
        status->setText("СЧЁТ ВНЕСЁН");
    else
        status->setText("ПРЕДСТОЯЩИЙ МАТЧ");
    layout->addWidget(status);

    // Mouse events may land on labels/child widgets, so forward them to the card.
    const auto children = card->findChildren<QWidget*>();
    for (QWidget *child : children)
        child->installEventFilter(this);

    return card;
}

void MainWindow::rebuildGameCards()
{
    if (!gamesGrid || !displayedMonth.isValid()) return;

    while (QLayoutItem *item = gamesGrid->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    selectedCardId = -1;
    selectedCard = nullptr;
    monthLabel->setText(monthTitle(displayedMonth));
    selectedDateLabel->setText(displayedMonth.toString("MMMM yyyy"));

    QSqlQuery q;
    q.prepare(R"(
        SELECT id, home, away, game_date, game_time, venue,
               home_score, away_score, stats_entered
        FROM games
        WHERE game_date >= ? AND game_date < ?
        ORDER BY game_date, game_time, id
    )");
    q.addBindValue(displayedMonth.toString(Qt::ISODate));
    q.addBindValue(displayedMonth.addMonths(1).toString(Qt::ISODate));
    if (!q.exec()) return;

    int row = 0;
    int col = 0;
    int count = 0;
    while (q.next()) {
        QWidget *card = createGameCard(q.value(0).toLongLong(),
                                       q.value(1).toString(),
                                       q.value(2).toString(),
                                       q.value(3).toString(),
                                       q.value(4).toString(),
                                       q.value(5).toString(),
                                       q.value(6), q.value(7), q.value(8).toInt());
        gamesGrid->addWidget(card, row, col);
        ++count;
        ++col;
        if (col >= 4) {
            col = 0;
            ++row;
        }
    }

    // Four columns on wide screens, with a minimum useful card width.
    for (int c = 0; c < 4; ++c)
        gamesGrid->setColumnStretch(c, 1);

    if (count == 0) {
        auto *empty = new QLabel("В этом месяце матчей нет");
        empty->setAlignment(Qt::AlignCenter);
        empty->setStyleSheet("color:#8f969f; font-size:18px; padding:60px;");
        gamesGrid->addWidget(empty, 0, 0, 1, 4);
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    QWidget *widget = qobject_cast<QWidget*>(watched);
    QWidget *card = widget;
    while (card && !card->property("gameId").isValid())
        card = card->parentWidget();

    if (card && card->property("gameId").isValid()) {
        const qint64 gameId = card->property("gameId").toLongLong();
        if (event->type() == QEvent::MouseButtonPress) {
            selectGameCard(gameId, card);
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            selectGameCard(gameId, card);
            addGameStats();
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::selectGameCard(qint64 gameId, QWidget *card)
{
    selectedCardId = gameId;
    if (selectedCard) {
        // Restore normal border by rebuilding the card's original style through a refresh.
        // Selection itself is indicated with a small overlay-like border.
        selectedCard->setProperty("selected", false);
        selectedCard->style()->unpolish(selectedCard);
        selectedCard->style()->polish(selectedCard);
    }
    selectedCard = card;
    selectedCard->setProperty("selected", true);
    selectedCard->setStyleSheet(card->styleSheet() +
                                " QFrame#gameCard { border: 3px solid #174e7d; }");
}

void MainWindow::loadGamesForDate(const QDate &date)
{
    Q_UNUSED(date);
    rebuildGameCards();
}

void MainWindow::loadAllGames()
{
    if (displayedMonth.isValid()) rebuildGameCards();
}

qint64 MainWindow::selectedGameId() const
{
    return selectedCardId;
}

void MainWindow::addGameStats()
{
    const qint64 id = selectedGameId();
    if (id < 0) {
        QMessageBox::information(this, "Статистика", "Сначала выбери карточку игры.");
        return;
    }

    GameDialog dlg(id, this);
    if (dlg.exec() == QDialog::Accepted) {
        rebuildGameCards();
        refreshStats();
        updateDashboardSummary();
    }
}

void MainWindow::editSelectedGame()
{
    addGameStats();
}

void MainWindow::deleteSelectedGame()
{
    const qint64 id = selectedGameId();
    if (id < 0) return;

    if (QMessageBox::question(this, "Удалить игру",
                              "Удалить выбранную игру и её статистику?") != QMessageBox::Yes)
        return;

    QSqlQuery q;
    q.prepare("DELETE FROM games WHERE id=?");
    q.addBindValue(id);
    q.exec();
    rebuildGameCards();
    refreshStats();
}

void MainWindow::importCalendar()
{
    const QString file = QFileDialog::getOpenFileName(
        this, "Выбери календарь", QString(), "iCalendar (*.ics);;Все файлы (*)");
    if (!file.isEmpty()) {
        loadCalendar(file);
        rebuildGameCards();
    }
}

void MainWindow::previousMonth()
{
    displayedMonth = displayedMonth.addMonths(-1);
    rebuildGameCards();
}

void MainWindow::nextMonth()
{
    displayedMonth = displayedMonth.addMonths(1);
    rebuildGameCards();
}

void MainWindow::goToday()
{
    const QDate today = QDate::currentDate();
    displayedMonth = QDate(today.year(), today.month(), 1);
    rebuildGameCards();
}

void MainWindow::addPlayer()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Игроки — Локомотив");
    dialog.resize(1040, 700);
    dialog.setMinimumSize(850, 580);
    dialog.setStyleSheet(R"(
        QDialog { background: #17191c; color: #f1f3f5; }
        QLabel { color: #e8eaed; }
        QLineEdit, QComboBox, QSpinBox, QDateEdit, QTextEdit {
            background: #25282d; color: #f1f3f5; border: 1px solid #41464e;
            border-radius: 8px; padding: 7px;
        }
        QListWidget { background: #17191c; border: none; }
        QListWidget::item { background: #22262c; border: 1px solid #343a42; border-radius: 12px; margin: 5px; padding: 10px; }
        QListWidget::item:selected { background: #263e52; border: 1px solid #3984b8; }
        QPushButton { background: #30353c; color: white; border: 1px solid #4a5059;
            border-radius: 8px; padding: 8px 14px; }
        QPushButton:hover { background: #3b424b; }
        QPushButton#primary { background: #174e7d; border-color: #24699f; }
    )");

    auto *root = new QVBoxLayout(&dialog);
    auto *header = new QLabel("<h2>Игроки</h2><span style='color:#9aa2ad'>Карточки команды и статистика по внесённым протоколам</span>");
    root->addWidget(header);

    auto *toolbar = new QHBoxLayout;
    auto *search = new QLineEdit;
    search->setPlaceholderText("Поиск игрока…");
    auto *teamFilter = new QComboBox;
    teamFilter->addItem("Все команды", "*");
    teamFilter->addItem("Локомотив", "Локомотив");
    teamFilter->addItem("Соперники", "opponents");
    auto *statusFilter = new QComboBox;
    statusFilter->addItem("Активные", 1);
    statusFilter->addItem("Архив", 0);
    statusFilter->addItem("Все", -1);
    toolbar->addWidget(search, 1);
    toolbar->addWidget(teamFilter);
    toolbar->addWidget(statusFilter);
    root->addLayout(toolbar);

    auto *cards = new QListWidget;
    cards->setViewMode(QListView::IconMode);
    cards->setResizeMode(QListView::Adjust);
    cards->setMovement(QListView::Static);
    cards->setWrapping(true);
    cards->setSpacing(8);
    cards->setGridSize(QSize(245, 126));
    cards->setWordWrap(true);
    root->addWidget(cards, 1);

    auto selectedId = [cards]() -> qint64 {
        auto *item = cards->currentItem();
        return item ? item->data(Qt::UserRole).toLongLong() : -1;
    };

    auto reload = [cards, search, teamFilter, statusFilter]() {
        cards->clear();
        QSqlQuery query;
        QString sql = R"(
            SELECT p.id, p.name, p.team, p.number, p.position, p.is_active, p.photo_path,
                   (SELECT COUNT(DISTINCT e.game_id) FROM game_events e
                    JOIN games g ON g.id=e.game_id
                    WHERE e.player_id=p.id AND (g.home='Локомотив' OR g.away='Локомотив')) AS games,
                   (SELECT COUNT(*) FROM game_events e WHERE e.player_id=p.id AND e.event_type='goal') AS goals,
                   (SELECT COUNT(*) FROM game_events e WHERE e.player_id=p.id AND e.event_type='assist') AS assists
            FROM players p
            WHERE (p.name LIKE ? OR p.team LIKE ?)
        )";
        const QString team = teamFilter->currentData().toString();
        if (team == "Локомотив") sql += " AND p.team='Локомотив'";
        else if (team == "opponents") sql += " AND p.team<>'Локомотив'";
        const int active = statusFilter->currentData().toInt();
        if (active >= 0) sql += QString(" AND COALESCE(p.is_active,1)=%1").arg(active);
        sql += " ORDER BY CASE WHEN p.team='Локомотив' THEN 0 ELSE 1 END, p.name COLLATE NOCASE";
        query.prepare(sql);
        const QString pattern = "%" + search->text().trimmed() + "%";
        query.addBindValue(pattern);
        query.addBindValue(pattern);
        if (!query.exec()) {
            QMessageBox::warning(cards, "Игроки", query.lastError().text());
            return;
        }
        while (query.next()) {
            const qint64 id = query.value(0).toLongLong();
            const QString name = query.value(1).toString();
            const QString teamName = query.value(2).toString();
            const QString number = query.value(3).isNull() ? "—" : query.value(3).toString();
            const QString position = query.value(4).toString().isEmpty() ? "Амплуа не указано" : query.value(4).toString();
            const bool activePlayer = query.value(5).toInt() != 0;
            const int games = query.value(7).toInt();
            const int goals = query.value(8).toInt();
            const int assists = query.value(9).toInt();
            const QString points = QString("%1 матч. с событиями   %2 Г   %3 А   %4 О")
                                       .arg(games).arg(goals).arg(assists).arg(goals + assists);
            QString label = QString("№%1  %2\n%3\n%4\n%5")
                                .arg(number).arg(name).arg(teamName).arg(position)
                                .arg(activePlayer ? points : "В АРХИВЕ");
            auto *item = new QListWidgetItem(label);
            item->setData(Qt::UserRole, id);
            item->setSizeHint(QSize(225, 112));
            if (!activePlayer) item->setForeground(QColor("#8c929b"));
            const QString photoPath = query.value(6).toString();
            if (!photoPath.isEmpty()) {
                QString absolute = photoPath;
                if (QDir::isRelativePath(absolute))
                    absolute = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/" + absolute;
                QPixmap photo(absolute);
                if (!photo.isNull()) item->setIcon(QIcon(photo.scaled(64, 64, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)));
            }
            cards->addItem(item);
        }
    };

    auto editPlayer = [&dialog, cards, selectedId, reload](bool isNew) {
        const qint64 id = isNew ? -1 : selectedId();
        if (!isNew && id < 0) {
            QMessageBox::information(&dialog, "Игрок", "Сначала выбери карточку игрока.");
            return;
        }
        QString nameValue, teamValue = "Локомотив", positionValue, handednessValue, photoValue, notesValue;
        QVariant numberValue, birthValue, heightValue, weightValue;
        if (!isNew) {
            QSqlQuery q;
            q.prepare("SELECT name, team, number, position, birth_date, height_cm, weight_kg, handedness, photo_path, notes FROM players WHERE id=?");
            q.addBindValue(id);
            if (!q.exec() || !q.next()) {
                QMessageBox::warning(&dialog, "Игрок", q.lastError().text());
                return;
            }
            nameValue=q.value(0).toString(); teamValue=q.value(1).toString(); numberValue=q.value(2);
            positionValue=q.value(3).toString(); birthValue=q.value(4); heightValue=q.value(5);
            weightValue=q.value(6); handednessValue=q.value(7).toString(); photoValue=q.value(8).toString();
            notesValue=q.value(9).toString();
        }

        QDialog form(&dialog);
        form.setWindowTitle(isNew ? "Новый игрок" : "Карточка игрока");
        form.resize(520, 620);
        auto *formLayout = new QFormLayout(&form);
        auto *name = new QLineEdit(nameValue);
        auto *team = new QLineEdit(teamValue);
        auto *number = new QSpinBox; number->setRange(0, 99); number->setSpecialValueText("—");
        if (numberValue.isValid() && !numberValue.isNull()) number->setValue(numberValue.toInt());
        auto *position = new QComboBox;
        position->addItem("— не указано —", "");
        position->addItem("Вратарь", "Вратарь");
        position->addItem("Защитник", "Защитник");
        position->addItem("Нападающий", "Нападающий");
        int posIndex=position->findData(positionValue); if(posIndex>=0) position->setCurrentIndex(posIndex);
        auto *birth = new QDateEdit; birth->setCalendarPopup(true); birth->setDisplayFormat("dd.MM.yyyy");
        birth->setSpecialValueText("Не указана"); birth->setDate(QDate(1900,1,1));
        if (birthValue.isValid() && !birthValue.toString().isEmpty()) { const QDate d=QDate::fromString(birthValue.toString(), Qt::ISODate); if(d.isValid()) birth->setDate(d); }
        auto *height = new QSpinBox; height->setRange(0, 250); height->setSpecialValueText("—"); if(heightValue.isValid()&&!heightValue.isNull()) height->setValue(heightValue.toInt());
        auto *weight = new QSpinBox; weight->setRange(0, 200); weight->setSpecialValueText("—"); if(weightValue.isValid()&&!weightValue.isNull()) weight->setValue(weightValue.toInt());
        auto *hand = new QComboBox; hand->addItem("— не указано —", ""); hand->addItem("Левый", "Левый"); hand->addItem("Правый", "Правый");
        int handIndex=hand->findData(handednessValue); if(handIndex>=0) hand->setCurrentIndex(handIndex);
        auto *photo = new QLineEdit(photoValue); photo->setReadOnly(true);
        auto *choosePhoto = new QPushButton("Выбрать фото…");
        auto *photoRow = new QWidget; auto *photoLayout = new QHBoxLayout(photoRow); photoLayout->setContentsMargins(0,0,0,0); photoLayout->addWidget(photo,1); photoLayout->addWidget(choosePhoto);
        QObject::connect(choosePhoto, &QPushButton::clicked, &form, [photo, id]() {
            const QString file = QFileDialog::getOpenFileName(nullptr, "Фото игрока", QString(), "Изображения (*.png *.jpg *.jpeg *.webp)");
            if (file.isEmpty()) return;
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/player_photos";
            if (!QDir().mkpath(dir)) { QMessageBox::warning(nullptr,"Фото","Не удалось создать каталог фотографий."); return; }
            QString base = QFileInfo(file).fileName();
            QString targetName = QString("%1_%2").arg(id > 0 ? QString::number(id) : QUuid::createUuid().toString(QUuid::WithoutBraces), base);
            QString target = dir + "/" + targetName;
            if (QFileInfo(file).absoluteFilePath() != QFileInfo(target).absoluteFilePath()) {
                if (QFile::exists(target)) QFile::remove(target);
                if (!QFile::copy(file, target)) { QMessageBox::warning(nullptr,"Фото","Не удалось скопировать фотографию."); return; }
            }
            photo->setText("player_photos/" + targetName);
        });
        auto *notes = new QTextEdit; notes->setPlainText(notesValue); notes->setMaximumHeight(100);
        formLayout->addRow("Фамилия и имя:", name); formLayout->addRow("Команда:", team);
        formLayout->addRow("Номер:", number); formLayout->addRow("Амплуа:", position);
        formLayout->addRow("Дата рождения:", birth); formLayout->addRow("Рост, см:", height);
        formLayout->addRow("Вес, кг:", weight); formLayout->addRow("Хват:", hand);
        formLayout->addRow("Фотография:", photoRow); formLayout->addRow("Заметки:", notes);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        formLayout->addRow(buttons);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &form, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &form, &QDialog::reject);
        if (form.exec() != QDialog::Accepted) return;
        const QString cleanName=name->text().trimmed(), cleanTeam=team->text().trimmed();
        if(cleanName.isEmpty()||cleanTeam.isEmpty()) { QMessageBox::warning(&form,"Проверка","Имя игрока и команда обязательны."); return; }
        QSqlQuery save;
        if(isNew) save.prepare("INSERT INTO players(name,team,number,position,birth_date,height_cm,weight_kg,handedness,photo_path,notes,is_active) VALUES(?,?,?,?,?,?,?,?,?,?,1)");
        else save.prepare("UPDATE players SET name=?,team=?,number=?,position=?,birth_date=?,height_cm=?,weight_kg=?,handedness=?,photo_path=?,notes=? WHERE id=?");
        save.addBindValue(cleanName); save.addBindValue(cleanTeam);
        save.addBindValue(number->value()==0 ? QVariant() : QVariant(number->value()));
        save.addBindValue(position->currentData().toString().isEmpty()?QVariant():QVariant(position->currentData().toString()));
        save.addBindValue(birth->date()==QDate(1900,1,1)?QVariant():QVariant(birth->date().toString(Qt::ISODate)));
        save.addBindValue(height->value()==0?QVariant():QVariant(height->value()));
        save.addBindValue(weight->value()==0?QVariant():QVariant(weight->value()));
        save.addBindValue(hand->currentData().toString().isEmpty()?QVariant():QVariant(hand->currentData().toString()));
        save.addBindValue(photo->text().isEmpty()?QVariant():QVariant(photo->text()));
        save.addBindValue(notes->toPlainText().trimmed().isEmpty()?QVariant():QVariant(notes->toPlainText().trimmed()));
        if(!isNew) save.addBindValue(id);
        if(!save.exec()) { QMessageBox::warning(&form,"Игрок","Не удалось сохранить карточку:\n"+save.lastError().text()); return; }
        reload();
    };

    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton("Добавить игрока"); add->setObjectName("primary");
    auto *edit = new QPushButton("Открыть карточку");
    auto *archive = new QPushButton("В архив / восстановить");
    auto *merge = new QPushButton("Объединить игроков…");
    auto *close = new QPushButton("Закрыть");
    buttons->addWidget(add); buttons->addWidget(edit); buttons->addWidget(archive);
    buttons->addWidget(merge); buttons->addStretch(); buttons->addWidget(close);
    root->addLayout(buttons);
    connect(search,&QLineEdit::textChanged,&dialog,[reload](){reload();});
    connect(teamFilter,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[reload](int){reload();});
    connect(statusFilter,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[reload](int){reload();});
    connect(add,&QPushButton::clicked,&dialog,[editPlayer](){editPlayer(true);});
    connect(edit,&QPushButton::clicked,&dialog,[editPlayer](){editPlayer(false);});
    connect(cards,&QListWidget::itemDoubleClicked,&dialog,[editPlayer](QListWidgetItem*){editPlayer(false);});
    connect(archive,&QPushButton::clicked,&dialog,[selectedId,&dialog,reload](){
        const qint64 id=selectedId(); if(id<0){QMessageBox::information(&dialog,"Игрок","Сначала выбери карточку.");return;}
        QSqlQuery q; q.prepare("UPDATE players SET is_active=CASE WHEN COALESCE(is_active,1)=1 THEN 0 ELSE 1 END WHERE id=?"); q.addBindValue(id);
        if(!q.exec()) QMessageBox::warning(&dialog,"Игрок",q.lastError().text()); else reload();
    });
    connect(merge, &QPushButton::clicked, &dialog, [&dialog, reload]() {
        QDialog mergeDialog(&dialog);
        mergeDialog.setWindowTitle("Объединение игроков");
        mergeDialog.resize(560, 230);
        auto *layout = new QVBoxLayout(&mergeDialog);
        layout->addWidget(new QLabel(
            "Выбери карточку, которую оставить, и карточку, которую присоединить. "
            "Статистика и связи матчей будут перенесены."));
        auto *keep = new QComboBox;
        auto *source = new QComboBox;
        auto fillPlayers = [](QComboBox *combo) {
            combo->clear();
            QSqlQuery q;
            if (!q.exec("SELECT id, name, team, COALESCE(is_active,1) FROM players ORDER BY team COLLATE NOCASE, name COLLATE NOCASE, id"))
                return false;
            while (q.next()) {
                const qint64 id = q.value(0).toLongLong();
                const QString label = QString("%1 — %2%3 [ID %4]")
                    .arg(q.value(1).toString(), q.value(2).toString(),
                         q.value(3).toInt() ? QString() : QString(" (архив)"), QString::number(id));
                combo->addItem(label, id);
            }
            return true;
        };
        if (!fillPlayers(keep) || !fillPlayers(source)) {
            QMessageBox::warning(&mergeDialog, "Объединение", "Не удалось загрузить список игроков.");
            return;
        }
        auto *form = new QFormLayout;
        form->addRow("Оставить карточку:", keep);
        form->addRow("Присоединить карточку:", source);
        layout->addLayout(form);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Ok)->setText("Продолжить");
        buttons->button(QDialogButtonBox::Cancel)->setText("Отмена");
        layout->addWidget(buttons);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &mergeDialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &mergeDialog, &QDialog::reject);
        if (mergeDialog.exec() != QDialog::Accepted) return;

        const qint64 keepId = keep->currentData().toLongLong();
        const qint64 sourceId = source->currentData().toLongLong();
        if (keepId <= 0 || sourceId <= 0 || keepId == sourceId) {
            QMessageBox::warning(&dialog, "Объединение", "Нужно выбрать две разные карточки.");
            return;
        }

        QSqlQuery details;
        details.prepare("SELECT id, name, team FROM players WHERE id IN (?,?) ORDER BY id");
        details.addBindValue(keepId);
        details.addBindValue(sourceId);
        if (!details.exec()) {
            QMessageBox::warning(&dialog, "Объединение", details.lastError().text());
            return;
        }
        QString keepName, keepTeam, sourceName, sourceTeam;
        while (details.next()) {
            const qint64 id = details.value(0).toLongLong();
            if (id == keepId) { keepName = details.value(1).toString(); keepTeam = details.value(2).toString(); }
            if (id == sourceId) { sourceName = details.value(1).toString(); sourceTeam = details.value(2).toString(); }
        }
        if (keepName.isEmpty() || sourceName.isEmpty()) {
            QMessageBox::warning(&dialog, "Объединение", "Одна из карточек больше не существует.");
            return;
        }
        const QString confirmText = QString(
            "Оставить:\n%1 (%2)\n\nПрисоединить и удалить исходную карточку:\n%3 (%4)\n\n"
            "Все голы, передачи и связи с матчами будут перенесены. Продолжить?")
            .arg(keepName, keepTeam, sourceName, sourceTeam);
        if (QMessageBox::question(&dialog, "Подтверждение объединения", confirmText,
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;

        QSqlDatabase db = QSqlDatabase::database();
        if (!db.transaction()) {
            QMessageBox::warning(&dialog, "Объединение", "Не удалось начать транзакцию:\n" + db.lastError().text());
            return;
        }
        auto run = [](const QString &sql, qint64 a, qint64 b = -1) {
            QSqlQuery q;
            q.prepare(sql);
            q.addBindValue(a);
            if (b >= 0) q.addBindValue(b);
            return q.exec() ? QString() : q.lastError().text();
        };
        QString error;
        // Preserve all roster links; INSERT OR IGNORE handles the same player already being in a roster.
        error = run("INSERT OR IGNORE INTO game_rosters(game_id,team,player_id,group_order,player_order) "
                    "SELECT game_id,team,?,group_order,player_order FROM game_rosters WHERE player_id=?", keepId, sourceId);
        if (error.isEmpty()) error = run("DELETE FROM game_rosters WHERE player_id=?", sourceId);
        // A game can contain only one shootout player in this schema. Prefer the kept player's record if both exist.
        if (error.isEmpty()) error = run("DELETE FROM shootouts WHERE player_id=? AND game_id IN "
                                         "(SELECT game_id FROM shootouts WHERE player_id=?)", sourceId, keepId);
        if (error.isEmpty()) error = run("UPDATE shootouts SET player_id=? WHERE player_id=?", keepId, sourceId);
        if (error.isEmpty()) error = run("UPDATE game_events SET player_id=? WHERE player_id=?", keepId, sourceId);
        // Fill empty profile fields from the merged card; never overwrite populated fields on the kept card.
        if (error.isEmpty()) {
            QSqlQuery metadata;
            metadata.prepare(R"(UPDATE players AS dst SET
                number=COALESCE(dst.number,(SELECT src.number FROM players src WHERE src.id=?)),
                position=COALESCE(NULLIF(dst.position,''),(SELECT src.position FROM players src WHERE src.id=?)),
                first_name=COALESCE(NULLIF(dst.first_name,''),(SELECT src.first_name FROM players src WHERE src.id=?)),
                last_name=COALESCE(NULLIF(dst.last_name,''),(SELECT src.last_name FROM players src WHERE src.id=?)),
                birth_date=COALESCE(NULLIF(dst.birth_date,''),(SELECT src.birth_date FROM players src WHERE src.id=?)),
                height_cm=COALESCE(dst.height_cm,(SELECT src.height_cm FROM players src WHERE src.id=?)),
                weight_kg=COALESCE(dst.weight_kg,(SELECT src.weight_kg FROM players src WHERE src.id=?)),
                handedness=COALESCE(NULLIF(dst.handedness,''),(SELECT src.handedness FROM players src WHERE src.id=?)),
                photo_path=COALESCE(NULLIF(dst.photo_path,''),(SELECT src.photo_path FROM players src WHERE src.id=?)),
                notes=COALESCE(NULLIF(dst.notes,''),(SELECT src.notes FROM players src WHERE src.id=?)),
                is_active=MAX(COALESCE(dst.is_active,1),COALESCE((SELECT src.is_active FROM players src WHERE src.id=?),1))
                WHERE dst.id=?)");
            for (int i = 0; i < 11; ++i) metadata.addBindValue(sourceId);
            metadata.addBindValue(keepId);
            if (!metadata.exec()) error = metadata.lastError().text();
        }
        if (error.isEmpty()) error = run("DELETE FROM players WHERE id=?", sourceId);
        if (error.isEmpty()) {
            QSqlQuery check;
            if (!check.exec("PRAGMA foreign_key_check")) error = check.lastError().text();
            else if (check.next()) error = "После объединения обнаружено нарушение внешних ключей.";
        }
        if (!error.isEmpty()) {
            db.rollback();
            QMessageBox::critical(&dialog, "Объединение отменено",
                                  "Изменения отменены, исходные записи сохранены.\n\n" + error);
            return;
        }
        if (!db.commit()) {
            const QString commitError = db.lastError().text();
            db.rollback();
            QMessageBox::critical(&dialog, "Объединение отменено", "Не удалось сохранить изменения:\n" + commitError);
            return;
        }
        QMessageBox::information(&dialog, "Объединение завершено",
                                 QString("Карточка «%1» объединена с «%2». Статистика сохранена.")
                                     .arg(sourceName, keepName));
        reload();
    });
    connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    reload();
    dialog.exec();
    loadPlayers();
    refreshStats();
}

void MainWindow::removePlayer()
{
    // Physical deletion is intentionally disabled: game_events, game_rosters and shootouts
    // reference players with ON DELETE CASCADE. The UI uses archive/restore instead.
}

void MainWindow::loadPlayers()
{
    // The player directory is opened on demand from the calendar toolbar.
}

void MainWindow::updateGameRow(int, qint64) {}
void MainWindow::updateStatsHeader()
{
    statsTable->horizontalHeader()->setStretchLastSection(true);
}

void MainWindow::updateDashboardSummary()
{
    if (!gamesCountLabel) return;

    QSqlQuery q(R"(
        SELECT
          COUNT(*) AS games,
          COALESCE(SUM(CASE WHEN (home='Локомотив' AND home_score > away_score)
                              OR (away='Локомотив' AND away_score > home_score) THEN 1 ELSE 0 END),0) AS wins,
          COALESCE(SUM(CASE WHEN (home='Локомотив' AND home_score < away_score)
                              OR (away='Локомотив' AND away_score < home_score) THEN 1 ELSE 0 END),0) AS losses,
          COALESCE(SUM(CASE WHEN home='Локомотив' THEN home_score WHEN away='Локомотив' THEN away_score ELSE 0 END),0) AS gf,
          COALESCE(SUM(CASE WHEN home='Локомотив' THEN away_score WHEN away='Локомотив' THEN home_score ELSE 0 END),0) AS ga
        FROM games
        WHERE home_score IS NOT NULL AND away_score IS NOT NULL
          AND (home='Локомотив' OR away='Локомотив')
    )");

    int games = 0, wins = 0, losses = 0, gf = 0, ga = 0;
    if (q.exec() && q.next()) {
        games = q.value("games").toInt();
        wins = q.value("wins").toInt();
        losses = q.value("losses").toInt();
        gf = q.value("gf").toInt();
        ga = q.value("ga").toInt();
    }

    gamesCountLabel->setText(QString::number(games));
    winsLabel->setText(QString::number(wins));
    lossesLabel->setText(QString::number(losses));
    goalsLabel->setText(QString::number(gf));
    concededLabel->setText(QString::number(ga));
    const int diff = gf - ga;
    diffLabel->setText(QString("%1%2").arg(diff >= 0 ? "+" : "").arg(diff));

    const QString season = games > 0 ? "СЕЗОН 2026/27" : "СЕЗОН 2026/27";
    seasonLabel->setText(QString("<b>ЛОКОМОТИВ</b>  •  %1").arg(season));
}

void MainWindow::refreshStats()
{
    QSqlQuery q(R"(
        SELECT p.name,
               COUNT(DISTINCT e.game_id) AS games,
               COALESCE(SUM(CASE WHEN e.event_type='goal' THEN 1 ELSE 0 END),0) AS goals,
               COALESCE(SUM(CASE WHEN e.event_type='assist' THEN 1 ELSE 0 END),0) AS assists
        FROM players p
        LEFT JOIN game_events e ON e.player_id=p.id
        WHERE p.team='Локомотив'
        GROUP BY p.id, p.name
        HAVING goals > 0 OR assists > 0
        ORDER BY (goals + assists) DESC, goals DESC, p.name COLLATE NOCASE
    )");

    statsTable->setSortingEnabled(false);
    statsTable->setRowCount(0);
    int row = 0;
    while (q.next()) {
        const int games = q.value(1).toInt();
        const int goals = q.value(2).toInt();
        const int assists = q.value(3).toInt();
        const int points = goals + assists;
        statsTable->insertRow(row);
        statsTable->setItem(row, 0, new QTableWidgetItem(q.value(0).toString()));
        statsTable->setItem(row, 1, new QTableWidgetItem(QString::number(games)));
        statsTable->setItem(row, 2, new QTableWidgetItem(QString::number(goals)));
        statsTable->setItem(row, 3, new QTableWidgetItem(QString::number(assists)));
        statsTable->setItem(row, 4, new QTableWidgetItem(QString::number(points)));
        ++row;
    }
    statsTable->resizeColumnsToContents();
    statsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    statsTable->setSortingEnabled(true);
    updateDashboardSummary();
}
