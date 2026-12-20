#pragma once

#include <QMainWindow>
#include <QDate>
#include <QTime>
#include <QMap>
#include <QVariant>

class QCalendarWidget;
class QTableWidget;
class QTableWidgetItem;
class QLabel;
class QPushButton;
class QTabWidget;
class QScrollArea;
class QWidget;
class QGridLayout;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onDateChanged(const QDate &date);
    void addGameStats();
    void editSelectedGame();
    void deleteSelectedGame();
    void addPlayer();
    void removePlayer();
    void importCalendar();
    void refreshStats();
    void previousMonth();
    void nextMonth();
    void goToday();

private:
    struct CalendarGame {
        QString uid;
        QString home;
        QString away;
        QDate date;
        QTime time;
        QString venue;
    };

    void setupDatabase();
    void setupUi();
    void loadCalendar(const QString &fileName);
    void insertCalendarGames();
    void loadGamesForDate(const QDate &date);
    void loadAllGames();
    void loadPlayers();
    void updateGameRow(int row, qint64 gameId);
    qint64 selectedGameId() const;
    void markCalendarDates();
    void updateStatsHeader();
    void updateDashboardSummary();
    void rebuildGameCards();
    QWidget *createGameCard(qint64 gameId,
                            const QString &home,
                            const QString &away,
                            const QString &date,
                            const QString &time,
                            const QString &venue,
                            const QVariant &homeScore,
                            const QVariant &awayScore,
                            int statsEntered);
    void selectGameCard(qint64 gameId, QWidget *card);
    QString cityFromVenue(const QString &venue) const;
    QString monthTitle(const QDate &date) const;

    // Kept for compatibility with the existing database/statistics code.
    QCalendarWidget *calendar = nullptr;
    QTableWidget *gamesTable = nullptr;
    QTableWidget *statsTable = nullptr;
    QLabel *selectedDateLabel = nullptr;
    QLabel *seasonLabel = nullptr;

    QScrollArea *gamesScroll = nullptr;
    QWidget *gamesContainer = nullptr;
    QGridLayout *gamesGrid = nullptr;
    QLabel *monthLabel = nullptr;
    QLabel *gamesCountLabel = nullptr;
    QLabel *winsLabel = nullptr;
    QLabel *lossesLabel = nullptr;
    QLabel *goalsLabel = nullptr;
    QLabel *concededLabel = nullptr;
    QLabel *diffLabel = nullptr;
    QDate displayedMonth;
    qint64 selectedCardId = -1;
    QWidget *selectedCard = nullptr;

    QList<CalendarGame> calendarGames;
    QMap<QDate, QList<int>> gamesByDate;
};
