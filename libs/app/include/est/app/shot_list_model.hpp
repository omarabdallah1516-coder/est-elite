#pragma once

#include <QAbstractListModel>
#include <QString>

#include <vector>

#include "est/pipeline/ingest.hpp"

namespace est::app {

/// Shots of the current session, newest last, for the shot list and the target view.
class ShotListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
public:
    enum Role {
        NumberRole = Qt::UserRole + 1,
        SighterRole,
        SeriesRole,
        ScoreTextRole,   ///< "10.4", or "—" when not scored
        DecimalRole,     ///< tenths, -1 when not scored
        InnerTenRole,
        XRole,           ///< mm; NaN when not located
        YRole,
        LocatedRole,
        StatusRole,      ///< VALID, BOUNDARY_UNCERTAIN, INVALID
        ReasonRole,
        UncertaintyRole, ///< 95 % radius in mm
    };
    Q_ENUM(Role)

    struct Item {
        int number = 0;
        bool sighter = false;
        int series = 0;
        int decimal_tenths = -1;
        bool inner_ten = false;
        bool located = false;
        double x_mm = 0.0;
        double y_mm = 0.0;
        QString status;
        QString reason;
        double uncertainty_mm = 0.0;
    };

    using QAbstractListModel::QAbstractListModel;

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void append(const pipeline::IngestResult& result, bool sighter);
    void clear();
    [[nodiscard]] const std::vector<Item>& items() const noexcept { return items_; }

signals:
    void countChanged();

private:
    std::vector<Item> items_;
};

/// "10.4" for 104 tenths.
[[nodiscard]] QString format_tenths(int tenths);

}  // namespace est::app
