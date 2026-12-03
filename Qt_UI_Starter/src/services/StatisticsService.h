#pragma once
#include "contracts/ServicePorts.h"
namespace fg {
class FG_UI_EXPORT StatisticsService : public IStatisticsService {
 Q_OBJECT
public:
 explicit StatisticsService(IRepository& repository, QObject* parent=nullptr);
Result<StatisticsSnapshot> statistics() const override;
Result<QVector<Task>> todayTasks() const override;
Result<DailyReview> dailyReview(const QDate& date) const override;
Result<QVector<DailyReview>> dailyReviews(const QDate& month) const override;
OperationResult saveDailyReview(const DailyReview& review) override;
private:
 IRepository& repository_;
};
}
