#pragma once

#include <QDialog>
#include <QDate>
#include <QList>
#include <QString>

class QComboBox;
class QSpinBox;
class QLineEdit;
class QCheckBox;
class QTableWidget;
class QLabel;
class QPushButton;

class GameDialog : public QDialog
{
    Q_OBJECT

public:
    explicit GameDialog(qint64 gameId, QWidget *parent = nullptr);

private slots:
    void addGoal();
    void removeEvent();
    void save();

private:
    struct GoalEvent {
        qint64 scorerId = 0;
        qint64 assist1Id = 0;
        qint64 assist2Id = 0;
        int period = 1;
        int timeSeconds = 0;
        QString manpower = "even";
    };

    void loadGame();
    void loadPlayers();
    void importRoster(const QString &team);
    void updateRosterButtons();
    void rebuildEvents();
    void fillPlayerCombo(QComboBox *combo, const QString &team);
    void loadShootout();
    bool parseEventTime(int &seconds) const;
    QString periodText(int period) const;
    QString eventTimeText(int seconds) const;
    QString playerName(qint64 id) const;
    QString playerTeam(qint64 id) const;
    bool isLokomotiv(const QString &team) const;
    QString teamShortName(const QString &team) const;

    qint64 gameId = 0;
    QString homeTeam;
    QString awayTeam;
    QString gameTitle;
    QDate gameDate;
    QString venue;
    QString gameTime;

    QLabel *titleLabel = nullptr;
    QLabel *dateTimeLabel = nullptr;
    QLabel *venueLabel = nullptr;
    QLabel *homeNameLabel = nullptr;
    QLabel *awayNameLabel = nullptr;
    QLabel *homeCityLabel = nullptr;
    QLabel *awayCityLabel = nullptr;
    QLabel *homeLogoLabel = nullptr;
    QLabel *awayLogoLabel = nullptr;
    QLabel *scoreLabel = nullptr;
    QLabel *periodSummaryLabel = nullptr;
    QLabel *matchStatusLabel = nullptr;
    QLabel *homeScoreCaption = nullptr;
    QLabel *awayScoreCaption = nullptr;

    QSpinBox *homeScore = nullptr;
    QSpinBox *awayScore = nullptr;

    QComboBox *scorerTeam = nullptr;
    QComboBox *goalPlayer = nullptr;
    QComboBox *assist1Player = nullptr;
    QComboBox *assist2Player = nullptr;
    QComboBox *periodCombo = nullptr;
    QComboBox *manpowerCombo = nullptr;
    QLineEdit *eventTime = nullptr;
    QCheckBox *shootoutCheck = nullptr;
    QComboBox *shootoutTeam = nullptr;
    QComboBox *shootoutPlayer = nullptr;
    QTableWidget *eventsTable = nullptr;
    QPushButton *homeRosterButton = nullptr;
    QPushButton *awayRosterButton = nullptr;

    QList<GoalEvent> goalEvents;
    bool shootoutEnabled = false;
    QString shootoutWinningTeam;
    qint64 shootoutPlayerId = 0;
};
