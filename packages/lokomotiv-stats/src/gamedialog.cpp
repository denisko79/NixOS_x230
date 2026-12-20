#include "gamedialog.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QLineEdit>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QInputDialog>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QSet>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSpinBox>
#include <QScrollArea>
#include <QSizePolicy>
#include <QFrame>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QColor>
#include <QFont>
#include <QMap>
#include <QStringList>
#include <QAbstractItemView>
#include <algorithm>
#include "teamutils.h"

// A player's display name may arrive as "Surname Firstname" or
// "Firstname Surname". Compare normalized name tokens independent of order.
static QString playerNameKey(const QString &name)
{
    QString cleaned = name.toCaseFolded().simplified();
    cleaned.replace(QChar(0x0451), QChar(0x0435)); // ё -> е
    cleaned.replace(QChar(0x0401), QChar(0x0415)); // Ё -> Е
    QStringList tokens = cleaned.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    for (QString &token : tokens) {
        token.remove(QRegularExpression(QStringLiteral("^[\\p{P}\\p{S}]+|[\\p{P}\\p{S}]+$")));
    }
    tokens.removeAll(QString());
    std::sort(tokens.begin(), tokens.end());
    return tokens.join(QLatin1Char(' '));
}

GameDialog::GameDialog(qint64 id, QWidget *parent)
    : QDialog(parent), gameId(id)
{
    setWindowTitle("Протокол матча");
    resize(1180, 850);
    // Do not require the whole page to fit on screen: the page itself scrolls.
    // This is important on 1366x768 / 1920x1080 setups with a top panel.
    setMinimumSize(900, 600);

    setStyleSheet(R"(
        QDialog { background: #f5f5f6; }
        QLabel { color: #17191c; }
        QFrame#matchHeader, QFrame#editorBox, QFrame#shootoutBox {
            background: #ffffff;
            border: 1px solid #e1e2e4;
            border-radius: 18px;
        }
        QLabel#smallCaption { color: #8b8e93; font-size: 11px; }
        QLabel#matchNumber { color: #17191c; font-size: 13px; }
        QLabel#dateTime { font-size: 17px; font-weight: 800; }
        QLabel#championship { color: #555960; font-size: 12px; }
        QLabel#venue { color: #777b80; font-size: 12px; }
        QLabel#teamName { font-size: 25px; font-weight: 800; }
        QLabel#teamCity { color: #777b80; font-size: 12px; }
        QLabel#score { font-size: 42px; font-weight: 500; }
        QLabel#periodSummary { color: #85898f; font-size: 12px; }
        QLabel#matchStatus { font-size: 12px; font-weight: 700; }
        QLabel#sectionTitle { font-size: 18px; font-weight: 800; }
        QTableWidget {
            background: #ffffff;
            border: none;
            gridline-color: #eeeeef;
            selection-background-color: #f3f4f5;
            selection-color: #17191c;
        }
        QTableWidget::item { padding: 7px; }
        QHeaderView::section {
            background: #ffffff; color: #8b8e93; border: none;
            border-bottom: 1px solid #e6e7e9; padding: 8px; font-size: 10px;
            font-weight: 700;
        }
        QComboBox, QLineEdit, QSpinBox {
            background: #ffffff; border: 1px solid #d9dbde; border-radius: 8px;
            padding: 7px 9px; min-height: 28px;
        }
        QPushButton {
            background: #ffffff; color: #25272a; border: 1px solid #d8dadd;
            border-radius: 10px; padding: 8px 14px; font-weight: 600;
        }
        QPushButton:hover { background: #f0f1f2; }
        QPushButton#primaryButton { background: #17191c; color: white; border-color: #17191c; }
        QPushButton#primaryButton:hover { background: #303338; }
    )");

    // The match page is intentionally scrollable. On a 768px-high desktop
    // the header + protocol + editor + shootout cannot all fit at once.
    // Without a scroll area Qt compresses the header and the logo widgets.
    auto *dialogRoot = new QVBoxLayout(this);
    dialogRoot->setContentsMargins(10, 10, 10, 10);
    dialogRoot->setSpacing(8);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");

    auto *page = new QWidget;
    page->setObjectName("matchPage");
    auto *root = new QVBoxLayout(page);
    root->setContentsMargins(6, 6, 6, 18);
    root->setSpacing(12);
    scroll->setWidget(page);
    dialogRoot->addWidget(scroll, 1);

    // ---------------------------------------------------------------
    // MATCH HEADER — deliberately close to the user's reference UI.
    // ---------------------------------------------------------------
    auto *header = new QFrame;
    header->setObjectName("matchHeader");
    auto *headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(24, 16, 24, 16);
    headerLayout->setSpacing(6);

    auto *topLine = new QHBoxLayout;
    titleLabel = new QLabel("Матч");
    titleLabel->setObjectName("matchNumber");
    dateTimeLabel = new QLabel;
    dateTimeLabel->setObjectName("dateTime");
    dateTimeLabel->setAlignment(Qt::AlignCenter);
    auto *championship = new QLabel("Регулярный чемпионат");
    championship->setObjectName("championship");
    championship->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    topLine->addWidget(titleLabel, 1);
    topLine->addWidget(dateTimeLabel, 1);
    topLine->addWidget(championship, 1);
    headerLayout->addLayout(topLine);

    venueLabel = new QLabel;
    venueLabel->setObjectName("venue");
    venueLabel->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(venueLabel);

    auto *teams = new QHBoxLayout;
    teams->setContentsMargins(8, 8, 8, 6);
    teams->setSpacing(24);

    // Left team: logo + name/city. This horizontal layout keeps the logos
    // fully inside the header instead of being pushed below it.
    auto *homeBlock = new QHBoxLayout;
    homeBlock->setSpacing(14);
    homeLogoLabel = new QLabel;
    homeLogoLabel->setFixedSize(92, 92);
    homeLogoLabel->setAlignment(Qt::AlignCenter);
    homeNameLabel = new QLabel;
    homeNameLabel->setObjectName("teamName");
    homeNameLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    homeNameLabel->setWordWrap(true);
    homeCityLabel = new QLabel;
    homeCityLabel->setObjectName("teamCity");
    homeCityLabel->setAlignment(Qt::AlignLeft);
    auto *homeText = new QVBoxLayout;
    homeText->setSpacing(2);
    homeText->addStretch();
    homeText->addWidget(homeNameLabel);
    homeText->addWidget(homeCityLabel);
    homeText->addStretch();
    homeBlock->addWidget(homeLogoLabel, 0, Qt::AlignVCenter);
    homeBlock->addLayout(homeText, 1);

    auto *scoreBlock = new QVBoxLayout;
    scoreBlock->setContentsMargins(8, 0, 8, 0);
    scoreBlock->setSpacing(2);
    matchStatusLabel = new QLabel("МАТЧ");
    matchStatusLabel->setObjectName("matchStatus");
    matchStatusLabel->setAlignment(Qt::AlignCenter);
    scoreLabel = new QLabel("—  —  —");
    scoreLabel->setObjectName("score");
    scoreLabel->setMinimumHeight(58);
    scoreLabel->setAlignment(Qt::AlignCenter);
    periodSummaryLabel = new QLabel;
    periodSummaryLabel->setObjectName("periodSummary");
    periodSummaryLabel->setAlignment(Qt::AlignCenter);
    scoreBlock->addStretch();
    scoreBlock->addWidget(matchStatusLabel);
    scoreBlock->addWidget(scoreLabel);
    scoreBlock->addWidget(periodSummaryLabel);
    scoreBlock->addStretch();

    // Right team: name/city + logo, mirrored to the left side.
    auto *awayBlock = new QHBoxLayout;
    awayBlock->setSpacing(14);
    awayLogoLabel = new QLabel;
    awayLogoLabel->setFixedSize(92, 92);
    awayLogoLabel->setAlignment(Qt::AlignCenter);
    awayNameLabel = new QLabel;
    awayNameLabel->setObjectName("teamName");
    awayNameLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    awayNameLabel->setWordWrap(true);
    awayCityLabel = new QLabel;
    awayCityLabel->setObjectName("teamCity");
    awayCityLabel->setAlignment(Qt::AlignRight);
    auto *awayText = new QVBoxLayout;
    awayText->setSpacing(2);
    awayText->addStretch();
    awayText->addWidget(awayNameLabel);
    awayText->addWidget(awayCityLabel);
    awayText->addStretch();
    awayBlock->addLayout(awayText, 1);
    awayBlock->addWidget(awayLogoLabel, 0, Qt::AlignVCenter);

    teams->addLayout(homeBlock, 3);
    teams->addLayout(scoreBlock, 2);
    teams->addLayout(awayBlock, 3);
    homeBlock->setStretch(0, 0);
    homeBlock->setStretch(1, 1);
    awayBlock->setStretch(0, 1);
    awayBlock->setStretch(1, 0);
    headerLayout->addLayout(teams);
    header->setFixedHeight(225);
    root->addWidget(header);

    auto *protocolTitle = new QLabel("ПРОТОКОЛ МАТЧА");
    protocolTitle->setObjectName("sectionTitle");
    root->addWidget(protocolTitle);

    eventsTable = new QTableWidget;
    eventsTable->setColumnCount(6);
    eventsTable->setHorizontalHeaderLabels({"Время", "Команда", "Гол", "Передачи", "Составы", "Счёт"});
    eventsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    eventsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    eventsTable->verticalHeader()->setVisible(false);
    eventsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    eventsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    eventsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    eventsTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    eventsTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    eventsTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    eventsTable->setMinimumHeight(250);
    eventsTable->setMaximumHeight(360);
    eventsTable->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    eventsTable->verticalHeader()->setDefaultSectionSize(34);
    root->addWidget(eventsTable, 1);

    // ---------------------------------------------------------------
    // EDITOR
    // ---------------------------------------------------------------
    auto *editor = new QFrame;
    editor->setObjectName("editorBox");
    auto *editorRoot = new QVBoxLayout(editor);
    editorRoot->setContentsMargins(16, 14, 16, 14);
    auto *editorTitle = new QLabel("Добавить шайбу / счёт");
    editorTitle->setObjectName("sectionTitle");
    editorRoot->addWidget(editorTitle);

    auto *scoreEditor = new QHBoxLayout;
    homeScoreCaption = new QLabel("Хозяева, счёт:");
    scoreEditor->addWidget(homeScoreCaption);
    homeScore = new QSpinBox;
    homeScore->setRange(0, 30);
    scoreEditor->addWidget(homeScore);
    scoreEditor->addSpacing(12);
    awayScoreCaption = new QLabel("Гости, счёт:");
    scoreEditor->addWidget(awayScoreCaption);
    awayScore = new QSpinBox;
    awayScore->setRange(0, 30);
    scoreEditor->addWidget(awayScore);
    scoreEditor->addStretch();
    editorRoot->addLayout(scoreEditor);

    auto *events = new QGridLayout;
    events->setHorizontalSpacing(10);
    events->setVerticalSpacing(7);

    scorerTeam = new QComboBox;
    goalPlayer = new QComboBox;
    assist1Player = new QComboBox;
    assist2Player = new QComboBox;
    periodCombo = new QComboBox;
    manpowerCombo = new QComboBox;
    manpowerCombo->addItem("Равенство", "even");
    manpowerCombo->addItem("Большинство", "power_play");
    manpowerCombo->addItem("Меньшинство", "shorthanded");
    periodCombo->addItem("1 период", 1);
    periodCombo->addItem("2 период", 2);
    periodCombo->addItem("3 период", 3);
    periodCombo->addItem("Овертайм", 4);

    eventTime = new QLineEdit("00:00");
    eventTime->setPlaceholderText("мм:сс");
    eventTime->setInputMask("00:00");
    eventTime->setAlignment(Qt::AlignCenter);
    eventTime->setMaximumWidth(90);

    events->addWidget(new QLabel("Команда"), 0, 0);
    events->addWidget(scorerTeam, 0, 1);
    events->addWidget(new QLabel("Гол"), 0, 2);
    events->addWidget(goalPlayer, 0, 3);
    events->addWidget(new QLabel("Период"), 0, 4);
    events->addWidget(periodCombo, 0, 5);
    events->addWidget(new QLabel("Время"), 0, 6);
    events->addWidget(eventTime, 0, 7);
    events->addWidget(new QLabel("Составы"), 1, 0);
    events->addWidget(manpowerCombo, 1, 1, 1, 2);

    events->addWidget(new QLabel("Передача 1"), 2, 0);
    events->addWidget(assist1Player, 2, 1, 1, 3);
    events->addWidget(new QLabel("Передача 2"), 2, 4);
    events->addWidget(assist2Player, 2, 5, 1, 3);

    auto *goalBtn = new QPushButton("+ Добавить гол");
    goalBtn->setObjectName("primaryButton");
    auto *removeBtn = new QPushButton("Удалить выбранный");
    events->addWidget(goalBtn, 3, 1, 1, 2);
    events->addWidget(removeBtn, 3, 3, 1, 2);
    homeRosterButton = new QPushButton("Загрузить состав хозяев");
    awayRosterButton = new QPushButton("Загрузить состав гостей");
    events->addWidget(homeRosterButton, 4, 1, 1, 3);
    events->addWidget(awayRosterButton, 4, 5, 1, 3);
    editorRoot->addLayout(events);
    editor->setMinimumHeight(275);
    editor->setMaximumHeight(310);
    root->addWidget(editor);

    // ---------------------------------------------------------------
    // SHOOTOUTS
    // ---------------------------------------------------------------
    auto *shootout = new QFrame;
    shootout->setObjectName("shootoutBox");
    auto *shootoutLayout = new QGridLayout(shootout);
    shootoutLayout->setContentsMargins(16, 12, 16, 12);
    shootoutCheck = new QCheckBox("Матч завершился по буллитам");
    shootoutTeam = new QComboBox;
    shootoutPlayer = new QComboBox;
    shootoutLayout->addWidget(shootoutCheck, 0, 0, 1, 2);
    shootoutLayout->addWidget(new QLabel("Победитель"), 1, 0);
    shootoutLayout->addWidget(shootoutTeam, 1, 1);
    shootoutLayout->addWidget(new QLabel("Решающий буллит"), 2, 0);
    shootoutLayout->addWidget(shootoutPlayer, 2, 1);
    auto *shootoutNote = new QLabel("Решающий буллит влияет на результат матча, но не считается голом игрока.");
    shootoutNote->setObjectName("smallCaption");
    shootoutLayout->addWidget(shootoutNote, 3, 0, 1, 2);
    shootout->setMinimumHeight(125);
    shootout->setMaximumHeight(140);
    root->addWidget(shootout);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    dialogRoot->addWidget(buttons, 0, Qt::AlignRight);

    connect(scorerTeam, &QComboBox::currentIndexChanged,
            this, [this](int) {
        const QString team = scorerTeam->currentData().toString();
        fillPlayerCombo(goalPlayer, team);
        fillPlayerCombo(assist1Player, team);
        fillPlayerCombo(assist2Player, team);
    });

    connect(shootoutCheck, &QCheckBox::toggled, this, [this](bool checked) {
        shootoutEnabled = checked;
        shootoutTeam->setEnabled(checked);
        shootoutPlayer->setEnabled(checked);
        if (checked) {
            const int winnerIndex = (homeScore->value() > awayScore->value()) ? 0 : 1;
            shootoutTeam->setCurrentIndex(winnerIndex);
            fillPlayerCombo(shootoutPlayer, shootoutTeam->currentData().toString());
        } else {
            shootoutPlayer->setCurrentIndex(0);
        }
    });

    connect(shootoutTeam, &QComboBox::currentIndexChanged, this, [this](int) {
        fillPlayerCombo(shootoutPlayer, shootoutTeam->currentData().toString());
    });

    connect(homeRosterButton, &QPushButton::clicked, this, [this]() { importRoster(homeTeam); });
    connect(awayRosterButton, &QPushButton::clicked, this, [this]() { importRoster(awayTeam); });
    connect(goalBtn, &QPushButton::clicked, this, &GameDialog::addGoal);
    connect(removeBtn, &QPushButton::clicked, this, &GameDialog::removeEvent);
    connect(buttons, &QDialogButtonBox::accepted, this, &GameDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &GameDialog::reject);

    loadGame();
    loadPlayers();
    loadShootout();
    rebuildEvents();
}

void GameDialog::loadGame()
{
    QSqlQuery q;
    q.prepare(R"(
        SELECT home, away, game_date, game_time, venue,
               home_score, away_score
        FROM games
        WHERE id=?
    )");
    q.addBindValue(gameId);

    if (!q.exec() || !q.next()) {
        QMessageBox::warning(this, "Игра", "Не удалось загрузить игру.");
        return;
    }

    homeTeam = q.value(0).toString();
    awayTeam = q.value(1).toString();
    gameDate = QDate::fromString(q.value(2).toString(), Qt::ISODate);
    gameTime = q.value(3).toString();
    venue = q.value(4).toString();

    homeNameLabel->setText(homeTeam);
    awayNameLabel->setText(awayTeam);
    homeScoreCaption->setText(homeTeam + " — счёт:");
    awayScoreCaption->setText(awayTeam + " — счёт:");
    homeCityLabel->setText(homeTeam == "Локомотив" ? "Ярославль" : "");
    awayCityLabel->setText(awayTeam == "Локомотив" ? "Ярославль" : "");

    const QString homeLogoPath = teamLogoResource(homeTeam);
    const QString awayLogoPath = teamLogoResource(awayTeam);
    homeLogoLabel->clear();
    awayLogoLabel->clear();
    if (!homeLogoPath.isEmpty()) {
        QPixmap px(homeLogoPath);
        homeLogoLabel->setPixmap(px.scaled(88, 88, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    if (!awayLogoPath.isEmpty()) {
        QPixmap px(awayLogoPath);
        awayLogoLabel->setPixmap(px.scaled(88, 88, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }

    const QString dateText = gameDate.isValid()
        ? gameDate.toString("dd MMMM yyyy")
        : q.value(2).toString();
    dateTimeLabel->setText(QString("%1  |  %2 МСК").arg(dateText, gameTime));
    venueLabel->setText(venue.isEmpty() ? QString() : QString("▣  %1").arg(venue));
    titleLabel->setText("МАТЧ");

    if (!q.value(5).isNull())
        homeScore->setValue(q.value(5).toInt());
    if (!q.value(6).isNull())
        awayScore->setValue(q.value(6).toInt());

    homeScore->setVisible(true);
    awayScore->setVisible(true);

    // Restore previously entered goals and assists.
    QMap<qint64, int> groupToGoal;
    QSqlQuery events;
    events.prepare(R"(
        SELECT event_group, player_id, event_type, period, event_time_seconds, manpower
        FROM game_events
        WHERE game_id=?
        ORDER BY event_group, id
    )");
    events.addBindValue(gameId);

    if (events.exec()) {
        while (events.next()) {
            const qint64 group = events.value(0).toLongLong();
            const qint64 playerId = events.value(1).toLongLong();
            const QString type = events.value(2).toString();

            if (type == "goal") {
                GoalEvent ev;
                ev.scorerId = playerId;
                ev.period = events.value(3).toInt();
                ev.timeSeconds = events.value(4).toInt();
                ev.manpower = events.value(5).toString();
                if (ev.manpower.isEmpty()) ev.manpower = "even";
                goalEvents.append(ev);
                groupToGoal[group] = goalEvents.size() - 1;
            } else if (type == "assist" && groupToGoal.contains(group)) {
                GoalEvent &ev = goalEvents[groupToGoal[group]];
                if (!ev.assist1Id)
                    ev.assist1Id = playerId;
                else if (!ev.assist2Id)
                    ev.assist2Id = playerId;
            }
        }
    }
}

void GameDialog::loadPlayers()
{
    scorerTeam->clear();
    scorerTeam->addItem(homeTeam, homeTeam);
    scorerTeam->addItem(awayTeam, awayTeam);
    scorerTeam->setCurrentIndex(0);

    shootoutTeam->clear();
    shootoutTeam->addItem(homeTeam, homeTeam);
    shootoutTeam->addItem(awayTeam, awayTeam);
    shootoutTeam->setCurrentIndex(0);

    fillPlayerCombo(goalPlayer, homeTeam);
    fillPlayerCombo(assist1Player, homeTeam);
    fillPlayerCombo(assist2Player, homeTeam);
    fillPlayerCombo(shootoutPlayer, homeTeam);
    updateRosterButtons();
}

void GameDialog::loadShootout()
{
    QSqlQuery q;
    q.prepare("SELECT team, player_id FROM shootouts WHERE game_id=? LIMIT 1");
    q.addBindValue(gameId);
    if (q.exec() && q.next()) {
        shootoutEnabled = true;
        shootoutCheck->setChecked(true);
        shootoutWinningTeam = q.value(0).toString();
        shootoutPlayerId = q.value(1).toLongLong();
        const int teamIndex = shootoutTeam->findData(shootoutWinningTeam);
        if (teamIndex >= 0)
            shootoutTeam->setCurrentIndex(teamIndex);
        fillPlayerCombo(shootoutPlayer, shootoutWinningTeam);
        const int playerIndex = shootoutPlayer->findData(shootoutPlayerId);
        if (playerIndex >= 0)
            shootoutPlayer->setCurrentIndex(playerIndex);
        shootoutTeam->setEnabled(true);
        shootoutPlayer->setEnabled(true);
    }
}

bool GameDialog::parseEventTime(int &seconds) const
{
    if (!eventTime) return false;
    const QString text = eventTime->text().trimmed();
    const QRegularExpression re("^(\\d{1,2}):([0-5]\\d)$");
    const auto match = re.match(text);
    if (!match.hasMatch())
        return false;
    const int minutes = match.captured(1).toInt();
    const int secs = match.captured(2).toInt();
    seconds = minutes * 60 + secs;
    return seconds <= 5999; // 99:59
}

void GameDialog::fillPlayerCombo(QComboBox *combo, const QString &team)
{
    const qint64 oldId = combo->currentData().toLongLong();
    combo->clear();
    combo->addItem("— нет —", 0);

    if (team.isEmpty()) {
        combo->setCurrentIndex(0);
        return;
    }

    QSqlQuery rosterCount;
    rosterCount.prepare("SELECT COUNT(*) FROM game_rosters WHERE game_id=? AND team=?");
    rosterCount.addBindValue(gameId);
    rosterCount.addBindValue(team);
    const bool hasRoster = rosterCount.exec() && rosterCount.next() && rosterCount.value(0).toInt() > 0;

    QSqlQuery q;
    if (hasRoster) {
                q.prepare(R"(SELECT p.id, p.name FROM game_rosters r
                     JOIN players p ON p.id=r.player_id
                     WHERE r.game_id=? AND r.team=? AND COALESCE(p.is_active, 1)=1
                     ORDER BY r.group_order, r.player_order, p.name)");
        q.addBindValue(gameId);
        q.addBindValue(team);
    } else {
        q.prepare("SELECT id, name FROM players WHERE team=? AND COALESCE(is_active, 1)=1 ORDER BY name");
        q.addBindValue(team);
    }
    if (q.exec()) {
        while (q.next())
            combo->addItem(q.value(1).toString(), q.value(0).toLongLong());
    }

    const int idx = combo->findData(oldId);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void GameDialog::updateRosterButtons()
{
    auto countFor = [this](const QString &team) {
        QSqlQuery q;
        q.prepare("SELECT COUNT(*) FROM game_rosters WHERE game_id=? AND team=?");
        q.addBindValue(gameId);
        q.addBindValue(team);
        return q.exec() && q.next() ? q.value(0).toInt() : 0;
    };
    homeRosterButton->setText(QString("Состав хозяев: %1 игроков").arg(countFor(homeTeam)));
    awayRosterButton->setText(QString("Состав гостей: %1 игроков").arg(countFor(awayTeam)));
}

void GameDialog::importRoster(const QString &team)
{
    QString initialText;
    QSqlQuery existing;
    existing.prepare(
        "SELECT p.name, r.group_order "
        "FROM game_rosters r "
        "JOIN players p ON p.id = r.player_id "
        "WHERE r.game_id = ? AND r.team = ? "
        "ORDER BY r.group_order, r.player_order");
    existing.addBindValue(gameId);
    existing.addBindValue(team);

    if (existing.exec()) {
        QStringList names;
        int previousGroup = -1;
        while (existing.next()) {
            const int currentGroup = existing.value(1).toInt();
            if (previousGroup >= 0 && currentGroup != previousGroup)
                names.append(QString());
            names.append(existing.value(0).toString());
            previousGroup = currentGroup;
        }
        initialText = names.join(QStringLiteral("\n"));
    }

    // If this team has not yet been entered for this match, offer its latest
    // roster from another match as a starting point. Nothing is copied until
    // the user confirms the preview below.
    if (initialText.isEmpty()) {
        QSqlQuery previous;
        previous.prepare(R"(
            SELECT p.name, r.group_order
            FROM game_rosters r
            JOIN players p ON p.id = r.player_id
            JOIN games g ON g.id = r.game_id
            WHERE r.team = ?
              AND r.game_id = (
                  SELECT g2.id FROM games g2
                  JOIN game_rosters r2 ON r2.game_id = g2.id AND r2.team = ?
                  WHERE g2.id <> ?
                  ORDER BY g2.game_date DESC, g2.id DESC
                  LIMIT 1
              )
            ORDER BY r.group_order, r.player_order
        )");
        previous.addBindValue(team);
        previous.addBindValue(team);
        previous.addBindValue(gameId);
        if (previous.exec()) {
            QStringList names;
            int previousGroup = -1;
            while (previous.next()) {
                const int currentGroup = previous.value(1).toInt();
                if (previousGroup >= 0 && currentGroup != previousGroup)
                    names.append(QString());
                names.append(previous.value(0).toString());
                previousGroup = currentGroup;
            }
            initialText = names.join(QStringLiteral("\n"));
            if (!initialText.isEmpty()) {
                const auto answer = QMessageBox::question(
                    this, QStringLiteral("Предыдущий состав"),
                    QStringLiteral("Найден состав команды «%1» из предыдущего матча.\n"
                                   "Использовать его как основу для нового состава?").arg(team),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
                if (answer != QMessageBox::Yes)
                    initialText.clear();
            }
        }
    }

    QString rosterText;
    const auto sourceChoice = QMessageBox::question(
        this, QStringLiteral("Импорт состава"),
        QStringLiteral("Загрузить состав из TXT-файла?\n\n"
                       "«Да» — выбрать файл.\n«Нет» — вставить или отредактировать текст."),
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
        QMessageBox::No);
    if (sourceChoice == QMessageBox::Cancel)
        return;

    if (sourceChoice == QMessageBox::Yes) {
        const QString fileName = QFileDialog::getOpenFileName(
            this, QStringLiteral("Открыть состав команды"), QString(),
            QStringLiteral("Текстовые файлы (*.txt);;Все файлы (*)"));
        if (fileName.isEmpty())
            return;
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, QStringLiteral("Импорт состава"),
                                 QStringLiteral("Не удалось открыть файл:\n%1").arg(file.errorString()));
            return;
        }
        QByteArray bytes = file.readAll();
        if (bytes.startsWith("\xEF\xBB\xBF"))
            bytes.remove(0, 3); // UTF-8 BOM
        rosterText = QString::fromUtf8(bytes);
    } else {
        bool accepted = false;
        rosterText = QInputDialog::getMultiLineText(
            this,
            QStringLiteral("Состав — %1").arg(team),
            QStringLiteral("Вставь список игроков. Пустые строки разделяют группы состава:"),
            initialText,
            &accepted);
        if (!accepted)
            return;
    }

    const QStringList lines = rosterText.split(QRegularExpression(QStringLiteral("\\r\\n|\\n|\\r")));
    struct ParsedPlayer {
        QString name;
        int group = 0;
        qint64 matchedPlayerId = 0;
        QString status;
    };
    QList<ParsedPlayer> parsed;
    QSet<QString> seenNames;
    int groupOrder = 0;
    int duplicateCount = 0;

    for (const QString &rawLine : lines) {
        const QString playerNameText = rawLine.trimmed();
        if (playerNameText.isEmpty()) {
            if (!parsed.isEmpty() && parsed.last().group == groupOrder)
                ++groupOrder;
            continue;
        }

        QString cleanedName = playerNameText;
        // Accept common roster formats: "23 Иванов Иван" / "23. Иванов Иван".
        cleanedName.remove(QRegularExpression(QStringLiteral("^#?\\d{1,3}[.)\\s]+")));
        cleanedName = cleanedName.trimmed();
        if (cleanedName.isEmpty())
            continue;

        const QString normalizedName = playerNameKey(cleanedName);
        if (normalizedName.isEmpty())
            continue;
        if (seenNames.contains(normalizedName)) {
            ++duplicateCount;
            continue;
        }
        seenNames.insert(normalizedName);
        parsed.append({cleanedName, groupOrder, 0, QStringLiteral("Будет добавлен или найден")});
    }

    if (parsed.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Состав"),
                                 QStringLiteral("В файле или тексте не найдено ни одного игрока. Состав не изменён."));
        return;
    }

    // Preview is deliberately read-only. The database is touched only after confirmation.
    QDialog preview(this);
    preview.setWindowTitle(QStringLiteral("Предварительный просмотр — %1").arg(team));
    preview.resize(620, 520);
    auto *previewLayout = new QVBoxLayout(&preview);
    auto *summary = new QLabel(
        QStringLiteral("Игроков: %1   •   Повторных строк пропущено: %2\n"
                       "Пустые строки в исходнике разделяют группы состава.")
            .arg(parsed.size()).arg(duplicateCount));
    summary->setWordWrap(true);
    previewLayout->addWidget(summary);
    auto *table = new QTableWidget(parsed.size(), 3, &preview);
    table->setHorizontalHeaderLabels({QStringLiteral("№"), QStringLiteral("Игрок"), QStringLiteral("Проверка")});
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    bool hasCrossTeamNameConflict = false;
    bool hasAmbiguousExistingPlayers = false;
    for (int i = 0; i < parsed.size(); ++i) {
        table->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
        table->setItem(i, 1, new QTableWidgetItem(parsed.at(i).name));

        // Resolve by normalized token set, not by the literal order of first/last name.
        // Keep the existing database name and ID; only reuse the matching player.
        QSqlQuery allTeamPlayers;
        allTeamPlayers.prepare("SELECT id, name, COALESCE(is_active,1) FROM players WHERE team=?");
        allTeamPlayers.addBindValue(team);
        QList<QVariantList> matches;
        if (allTeamPlayers.exec()) {
            while (allTeamPlayers.next()) {
                if (playerNameKey(allTeamPlayers.value(1).toString()) == playerNameKey(parsed[i].name))
                    matches.append({allTeamPlayers.value(0), allTeamPlayers.value(1), allTeamPlayers.value(2)});
            }
        }

        QString status = QStringLiteral("Новый игрок");
        if (matches.size() == 1) {
            parsed[i].matchedPlayerId = matches.first().at(0).toLongLong();
            const bool active = matches.first().at(2).toInt() != 0;
            const QString existingName = matches.first().at(1).toString();
            if (existingName.compare(parsed[i].name, Qt::CaseInsensitive) != 0)
                status = QStringLiteral("Совпадение по имени: %1").arg(existingName);
            else
                status = active ? QStringLiteral("Уже в справочнике") : QStringLiteral("Будет восстановлен из архива");
        } else if (matches.size() > 1) {
            status = QStringLiteral("Неоднозначно: несколько похожих записей");
            hasAmbiguousExistingPlayers = true;
        } else {
            QSqlQuery otherTeam;
            otherTeam.prepare("SELECT team FROM players WHERE name=? COLLATE NOCASE LIMIT 1");
            otherTeam.addBindValue(parsed.at(i).name);
            if (otherTeam.exec() && otherTeam.next()) {
                status = QStringLiteral("Конфликт: уже есть в команде «%1»").arg(otherTeam.value(0).toString());
                hasCrossTeamNameConflict = true;
            }
        }
        table->setItem(i, 2, new QTableWidgetItem(status));
    }
    int alreadyExistsCount = 0;
    int missingCount = 0;
    QStringList missingNames;
    for (const ParsedPlayer &entry : parsed) {
        if (entry.matchedPlayerId > 0) {
            ++alreadyExistsCount;
        } else {
            ++missingCount;
            missingNames.append(entry.name);
        }
    }

    summary->setText(
        QStringLiteral("В составе: %1 игроков. Уже есть в справочнике: %2. Новых: %3. "
                       "Повторных строк в исходнике пропущено: %4\n"
                       "Существующие карточки будут использованы повторно; новые будут созданы только для отсутствующих игроков. "
                       "Пустые строки в исходнике разделяют группы состава.")
            .arg(parsed.size()).arg(alreadyExistsCount).arg(missingCount).arg(duplicateCount));
    previewLayout->addWidget(table);
    auto *previewButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &preview);
    previewButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Продолжить"));
    previewButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Отмена"));
    previewLayout->addWidget(previewButtons);
    connect(previewButtons, &QDialogButtonBox::accepted, &preview, &QDialog::accept);
    connect(previewButtons, &QDialogButtonBox::rejected, &preview, &QDialog::reject);
    if (preview.exec() != QDialog::Accepted)
        return;
    if (hasAmbiguousExistingPlayers) {
        QMessageBox::warning(this, QStringLiteral("Неоднозначные совпадения"),
                             QStringLiteral("В справочнике найдены несколько записей с одинаковым набором частей имени. "
                                            "Импорт отменён, чтобы случайно не связать состав не с тем игроком."));
        return;
    }
    if (hasCrossTeamNameConflict) {
        QMessageBox::warning(this, QStringLiteral("Конфликт имён"),
                             QStringLiteral("Некоторые игроки уже существуют в другой команде. "
                                            "Текущая схема базы запрещает одинаковые имена в разных командах. "
                                            "Состав не изменён. Сначала потребуется отдельная миграция ограничения UNIQUE(name)."));
        return;
    }

    QString confirmationText =
        QStringLiteral("Проверка состава команды «%1» завершена.\n\n"
                       "Уже существуют в справочнике: %2\n"
                       "Отсутствуют и будут добавлены: %3\n\n"
                       "Добавить только отсутствующих игроков и использовать существующие карточки для остальных?")
            .arg(team).arg(alreadyExistsCount).arg(missingCount);

    if (missingCount > 0 && !missingNames.isEmpty()) {
        confirmationText += QStringLiteral("\n\nНовые игроки:\n%1")
                                .arg(missingNames.join(QStringLiteral("\n")));
    }

    const auto importAnswer = QMessageBox::question(
        this, QStringLiteral("Проверка игроков"), confirmationText,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (importAnswer != QMessageBox::Yes)
        return;

    QSqlDatabase database = QSqlDatabase::database();
    if (!database.transaction()) {
        QMessageBox::warning(this, QStringLiteral("Состав"),
                             QStringLiteral("Не удалось начать транзакцию базы данных: %1").arg(database.lastError().text()));
        return;
    }

    QSqlQuery deleteQuery;
    deleteQuery.prepare("DELETE FROM game_rosters WHERE game_id = ? AND team = ?");
    deleteQuery.addBindValue(gameId);
    deleteQuery.addBindValue(team);
    if (!deleteQuery.exec()) {
        database.rollback();
        QMessageBox::warning(this, QStringLiteral("Состав"), deleteQuery.lastError().text());
        return;
    }

    int playerOrder = 0;
    for (const ParsedPlayer &entry : parsed) {
        qint64 currentPlayerId = entry.matchedPlayerId;
        if (currentPlayerId > 0) {
            QSqlQuery activateQuery;
            activateQuery.prepare("UPDATE players SET is_active=1 WHERE id=?");
            activateQuery.addBindValue(currentPlayerId);
            if (!activateQuery.exec()) {
                database.rollback();
                QMessageBox::warning(this, QStringLiteral("Состав"), activateQuery.lastError().text());
                return;
            }
        } else {
            QSqlQuery insertPlayerQuery;
            insertPlayerQuery.prepare("INSERT INTO players(name,team) VALUES(?,?)");
            insertPlayerQuery.addBindValue(entry.name);
            insertPlayerQuery.addBindValue(team);
            if (!insertPlayerQuery.exec()) {
                database.rollback();
                QMessageBox::warning(this, QStringLiteral("Состав"), insertPlayerQuery.lastError().text());
                return;
            }
            currentPlayerId = insertPlayerQuery.lastInsertId().toLongLong();
        }

        QSqlQuery insertRosterQuery;
        insertRosterQuery.prepare(
            "INSERT INTO game_rosters(game_id,team,player_id,group_order,player_order) VALUES(?,?,?,?,?)");
        insertRosterQuery.addBindValue(gameId);
        insertRosterQuery.addBindValue(team);
        insertRosterQuery.addBindValue(currentPlayerId);
        insertRosterQuery.addBindValue(entry.group);
        insertRosterQuery.addBindValue(playerOrder++);
        if (!insertRosterQuery.exec()) {
            database.rollback();
            QMessageBox::warning(this, QStringLiteral("Состав"), insertRosterQuery.lastError().text());
            return;
        }
    }

    if (!database.commit()) {
        database.rollback();
        QMessageBox::warning(this, QStringLiteral("Состав"), database.lastError().text());
        return;
    }

    if (scorerTeam->currentData().toString() == team) {
        fillPlayerCombo(goalPlayer, team);
        fillPlayerCombo(assist1Player, team);
        fillPlayerCombo(assist2Player, team);
    }
    if (shootoutTeam->currentData().toString() == team)
        fillPlayerCombo(shootoutPlayer, team);

    updateRosterButtons();
    QMessageBox::information(this, QStringLiteral("Импорт состава"),
                             QStringLiteral("Состав команды «%1» сохранён.\n"
                                            "Использовано существующих игроков: %2\n"
                                            "Добавлено новых игроков: %3")
                                 .arg(team).arg(alreadyExistsCount).arg(missingCount));
}

QString GameDialog::playerName(qint64 id) const
{
    if (!id)
        return "—";

    QSqlQuery q;
    q.prepare("SELECT name FROM players WHERE id=?");
    q.addBindValue(id);
    if (q.exec() && q.next())
        return q.value(0).toString();

    return "?";
}

QString GameDialog::playerTeam(qint64 id) const
{
    if (!id)
        return {};

    QSqlQuery q;
    q.prepare("SELECT team FROM players WHERE id=?");
    q.addBindValue(id);
    if (q.exec() && q.next())
        return q.value(0).toString();

    return "?";
}

bool GameDialog::isLokomotiv(const QString &team) const
{
    return team.compare("Локомотив", Qt::CaseInsensitive) == 0;
}

void GameDialog::addGoal()
{
    const QString team = scorerTeam->currentData().toString();
    const qint64 scorer = goalPlayer->currentData().toLongLong();

    if (team.isEmpty()) {
        QMessageBox::information(this, "Гол", "Выбери команду.");
        return;
    }

    if (!scorer) {
        QMessageBox::information(this, "Гол", "Выбери игрока, который забил гол.");
        return;
    }

    // Prevent entering more goals than the score currently entered for this team.
    int currentGoals = 0;
    for (const GoalEvent &event : goalEvents) {
        if (playerTeam(event.scorerId) == team)
            ++currentGoals;
    }

    const int allowedGoals = (team == homeTeam)
        ? homeScore->value()
        : awayScore->value();

    if (currentGoals >= allowedGoals) {
        QMessageBox::information(
            this, "Гол",
            QString("Для %1 уже внесено %2 гол(ов), а в счёте указано %3.")
                .arg(team)
                .arg(currentGoals)
                .arg(allowedGoals));
        return;
    }

    int eventSeconds = 0;
    if (!parseEventTime(eventSeconds)) {
        QMessageBox::information(
            this, "Гол",
            "Время должно быть в формате мм:сс (например, 37:39, 52:14 или 62:31).");
        return;
    }

    GoalEvent ev;
    ev.scorerId = scorer;
    ev.assist1Id = assist1Player->currentData().toLongLong();
    ev.assist2Id = assist2Player->currentData().toLongLong();
    ev.period = periodCombo->currentData().toInt();
    ev.timeSeconds = eventSeconds;
    ev.manpower = manpowerCombo->currentData().toString();

    // Один игрок не может быть одновременно двумя ассистентами или автором гола.
    if (ev.assist1Id == ev.scorerId)
        ev.assist1Id = 0;
    if (ev.assist2Id == ev.scorerId || ev.assist2Id == ev.assist1Id)
        ev.assist2Id = 0;

    goalEvents.append(ev);
    rebuildEvents();

    // После добавления гола очищаем выбор ассистентов, чтобы случайно не
    // повторить предыдущую комбинацию.
    assist1Player->setCurrentIndex(0);
    assist2Player->setCurrentIndex(0);
}

QString GameDialog::periodText(int period) const
{
    if (period >= 4) return "ОТ";
    return QString::number(period);
}

QString GameDialog::eventTimeText(int seconds) const
{
    const int minutes = qMax(0, seconds) / 60;
    const int secs = qMax(0, seconds) % 60;
    return QString("%1:%2").arg(minutes, 2, 10, QLatin1Char('0')).arg(secs, 2, 10, QLatin1Char('0'));
}

void GameDialog::rebuildEvents()
{
    eventsTable->setRowCount(0);

    for (int period = 1; period <= 4; ++period) {
        QList<int> indexes;
        for (int i = 0; i < goalEvents.size(); ++i) {
            if (goalEvents.at(i).period == period)
                indexes.append(i);
        }
        if (indexes.isEmpty())
            continue;

        std::sort(indexes.begin(), indexes.end(), [this](int a, int b) {
            return goalEvents.at(a).timeSeconds < goalEvents.at(b).timeSeconds;
        });

        const int headerRow = eventsTable->rowCount();
        eventsTable->insertRow(headerRow);
        eventsTable->setSpan(headerRow, 0, 1, 6);
        auto *periodItem = new QTableWidgetItem(
            period >= 4 ? "ОВЕРТАЙМ" : QString("%1 ПЕРИОД").arg(period));
        periodItem->setTextAlignment(Qt::AlignCenter);
        periodItem->setForeground(QColor("#777b80"));
        QFont f = periodItem->font();
        f.setBold(true);
        periodItem->setFont(f);
        eventsTable->setItem(headerRow, 0, periodItem);

        int homeRunning = 0;
        int awayRunning = 0;
        for (int p = 1; p <= period; ++p) {
            for (const GoalEvent &g : goalEvents) {
                if (g.period != p) continue;
                const QString team = playerTeam(g.scorerId);
                if (team == homeTeam) ++homeRunning;
                else if (team == awayTeam) ++awayRunning;
            }
        }

        for (const int index : indexes) {
            const GoalEvent &e = goalEvents.at(index);
            const int row = eventsTable->rowCount();
            eventsTable->insertRow(row);

            const QString team = playerTeam(e.scorerId);
            QStringList assists;
            if (e.assist1Id) assists << playerName(e.assist1Id);
            if (e.assist2Id) assists << playerName(e.assist2Id);

            // Running score at the exact event, not the final score.
            int eventHome = 0;
            int eventAway = 0;
            for (int p = 1; p <= 4; ++p) {
                for (const GoalEvent &g : goalEvents) {
                    if (g.period != p) continue;
                    if (p < e.period || (p == e.period && g.timeSeconds <= e.timeSeconds)) {
                        const QString gt = playerTeam(g.scorerId);
                        if (gt == homeTeam) ++eventHome;
                        else if (gt == awayTeam) ++eventAway;
                    }
                }
            }

            auto *time = new QTableWidgetItem(eventTimeText(e.timeSeconds));
            time->setTextAlignment(Qt::AlignCenter);
            time->setData(Qt::UserRole, index);
            auto *teamItem = new QTableWidgetItem(team);
            auto *scorer = new QTableWidgetItem(playerName(e.scorerId));
            auto *assist = new QTableWidgetItem(assists.isEmpty() ? "—" : assists.join(", "));
            auto *score = new QTableWidgetItem(QString("%1 — %2").arg(eventHome).arg(eventAway));
            score->setTextAlignment(Qt::AlignCenter);

            eventsTable->setItem(row, 0, time);
            eventsTable->setItem(row, 1, teamItem);
            eventsTable->setItem(row, 2, scorer);
            eventsTable->setItem(row, 3, assist);
            QString manpowerText = "Равенство";
            if (e.manpower == "power_play") manpowerText = "Большинство";
            else if (e.manpower == "shorthanded") manpowerText = "Меньшинство";
            eventsTable->setItem(row, 4, new QTableWidgetItem(manpowerText));
            eventsTable->setItem(row, 5, score);
        }
    }

    if (!homeScore->text().isEmpty() && !awayScore->text().isEmpty())
        scoreLabel->setText(QString("%1  —  %2").arg(homeScore->value()).arg(awayScore->value()));

    QStringList periodScores;
    for (int p = 1; p <= 3; ++p) {
        int h = 0, a = 0;
        for (const GoalEvent &e : goalEvents) {
            if (e.period != p) continue;
            const QString team = playerTeam(e.scorerId);
            if (team == homeTeam) ++h;
            else if (team == awayTeam) ++a;
        }
        periodScores << QString("%1:%2").arg(h).arg(a);
    }

    int otH = 0, otA = 0;
    for (const GoalEvent &e : goalEvents) {
        if (e.period != 4) continue;
        const QString team = playerTeam(e.scorerId);
        if (team == homeTeam) ++otH;
        else if (team == awayTeam) ++otA;
    }
    if (otH || otA || shootoutEnabled)
        periodScores << QString("ОТ %1:%2").arg(otH).arg(otA);

    periodSummaryLabel->setText(periodScores.join("   "));

    if (shootoutEnabled)
        matchStatusLabel->setText("МАТЧ ЗАВЕРШЁН  •  БУЛЛИТЫ");
    else if (!goalEvents.isEmpty())
        matchStatusLabel->setText("МАТЧ ЗАВЕРШЁН");
    else
        matchStatusLabel->setText("ПРОТОКОЛ");
}

void GameDialog::removeEvent()
{
    const int row = eventsTable->currentRow();
    if (row < 0) return;

    QTableWidgetItem *item = eventsTable->item(row, 0);
    if (!item) return;
    const int eventIndex = item->data(Qt::UserRole).toInt();
    if (eventIndex < 0 || eventIndex >= goalEvents.size()) return;

    goalEvents.removeAt(eventIndex);
    rebuildEvents();
}

void GameDialog::save()
{
    int homeGoals = 0;
    int awayGoals = 0;
    for (const GoalEvent &e : goalEvents) {
        const QString team = playerTeam(e.scorerId);
        if (team == homeTeam) ++homeGoals;
        else if (team == awayTeam) ++awayGoals;
    }

    const QString selectedShootoutTeam = shootoutEnabled
        ? shootoutTeam->currentData().toString() : QString();
    const qint64 selectedShootoutPlayer = shootoutEnabled
        ? shootoutPlayer->currentData().toLongLong() : 0;

    if (shootoutEnabled) {
        if (selectedShootoutTeam.isEmpty() || !selectedShootoutPlayer) {
            QMessageBox::warning(this, "Буллиты",
                                 "Выбери команду и игрока, забившего победный буллит.");
            return;
        }

        const int hs = homeScore->value();
        const int as = awayScore->value();
        if (qAbs(hs - as) != 1) {
            QMessageBox::warning(
                this, "Буллиты",
                "При победе по буллитам итоговый счёт должен отличаться на одну шайбу.");
            return;
        }

        const QString scoreWinner = (hs > as) ? homeTeam : awayTeam;
        if (scoreWinner != selectedShootoutTeam) {
            QMessageBox::warning(this, "Буллиты",
                                 "Команда победного буллита должна совпадать с победителем матча.");
            return;
        }

        if (selectedShootoutTeam == homeTeam) ++homeGoals;
        else if (selectedShootoutTeam == awayTeam) ++awayGoals;
    }

    if (homeGoals != homeScore->value() || awayGoals != awayScore->value()) {
        QMessageBox::warning(
            this, "Проверка протокола",
            QString("Счёт и протокол не совпадают.\n\n"
                    "%1: счёт %2, шайб в протоколе %3\n"
                    "%4: счёт %5, шайб в протоколе %6\n\n"
                    "При буллитах победный буллит не считается обычной шайбой и не попадает в статистику игрока.")
                .arg(homeTeam).arg(homeScore->value()).arg(homeGoals)
                .arg(awayTeam).arg(awayScore->value()).arg(awayGoals));
        return;
    }

    QSqlDatabase db = QSqlDatabase::database();
    if (!db.transaction()) {
        QMessageBox::warning(this, "Сохранение", "Не удалось начать транзакцию.");
        return;
    }

    QSqlQuery del;
    del.prepare("DELETE FROM game_events WHERE game_id=?");
    del.addBindValue(gameId);
    if (!del.exec()) {
        db.rollback();
        QMessageBox::warning(this, "Сохранение", del.lastError().text());
        return;
    }

    QSqlQuery delShootout;
    delShootout.prepare("DELETE FROM shootouts WHERE game_id=?");
    delShootout.addBindValue(gameId);
    if (!delShootout.exec()) {
        db.rollback();
        QMessageBox::warning(this, "Сохранение", delShootout.lastError().text());
        return;
    }

    if (shootoutEnabled) {
        QSqlQuery so;
        so.prepare("INSERT INTO shootouts(game_id, team, player_id) VALUES(?,?,?)");
        so.addBindValue(gameId);
        so.addBindValue(selectedShootoutTeam);
        so.addBindValue(selectedShootoutPlayer);
        if (!so.exec()) {
            db.rollback();
            QMessageBox::warning(this, "Сохранение", so.lastError().text());
            return;
        }
    }

    QSqlQuery ins;
    ins.prepare(
        "INSERT INTO game_events(game_id, player_id, event_type, event_group, period, event_time_seconds, manpower) "
        "VALUES(?,?,?,?,?,?,?)");

    qint64 group = 1;
    for (const GoalEvent &e : goalEvents) {
        ins.addBindValue(gameId);
        ins.addBindValue(e.scorerId);
        ins.addBindValue("goal");
        ins.addBindValue(group);
        ins.addBindValue(e.period);
        ins.addBindValue(e.timeSeconds);
        ins.addBindValue(e.manpower);
        if (!ins.exec()) {
            db.rollback();
            QMessageBox::warning(this, "Сохранение", ins.lastError().text());
            return;
        }
        ins.finish();

        for (const qint64 assist : {e.assist1Id, e.assist2Id}) {
            if (!assist)
                continue;

            ins.addBindValue(gameId);
            ins.addBindValue(assist);
            ins.addBindValue("assist");
            ins.addBindValue(group);
            ins.addBindValue(e.period);
            ins.addBindValue(e.timeSeconds);
            ins.addBindValue("even");
            if (!ins.exec()) {
                db.rollback();
                QMessageBox::warning(this, "Сохранение", ins.lastError().text());
                return;
            }
            ins.finish();
        }

        ++group;
    }

    QSqlQuery score;
    score.prepare(
        "UPDATE games SET home_score=?, away_score=?, stats_entered=1 WHERE id=?");
    score.addBindValue(homeScore->value());
    score.addBindValue(awayScore->value());
    score.addBindValue(gameId);

    if (!score.exec()) {
        db.rollback();
        QMessageBox::warning(this, "Сохранение", score.lastError().text());
        return;
    }

    if (!db.commit()) {
        QMessageBox::warning(this, "Сохранение", db.lastError().text());
        return;
    }

    accept();
}
