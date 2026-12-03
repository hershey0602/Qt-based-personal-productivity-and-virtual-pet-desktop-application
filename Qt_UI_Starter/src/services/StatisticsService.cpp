#include "StatisticsService.h"

namespace fg {
Result<DailyReview> StatisticsService::dailyReview(const QDate& date)const{return repository_.dailyReview(date);}
Result<QVector<DailyReview>> StatisticsService::dailyReviews(const QDate& month)const{return repository_.dailyReviews(month);}
OperationResult StatisticsService::saveDailyReview(const DailyReview& review){return repository_.saveDailyReview(review);}
StatisticsService::StatisticsService(IRepository& repository, QObject* parent)
    : IStatisticsService(parent), repository_(repository)
{
}

Result<StatisticsSnapshot> StatisticsService::statistics() const
{
    return repository_.statistics(QDate::currentDate());
}

Result<QVector<Task>> StatisticsService::todayTasks() const
{
    return repository_.todayTasks(QDate::currentDate(), 3);
}
}
