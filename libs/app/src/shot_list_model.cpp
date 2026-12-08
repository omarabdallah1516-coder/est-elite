#include "est/app/shot_list_model.hpp"

#include <cmath>
#include <limits>

namespace est::app {

QString format_tenths(int tenths) {
    return QStringLiteral("%1.%2").arg(tenths / 10).arg(tenths % 10);
}

int ShotListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(items_.size());
}

QVariant ShotListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount()) {
        return {};
    }
    const Item& it = items_[static_cast<std::size_t>(index.row())];
    switch (role) {
        case NumberRole: return it.number;
        case SighterRole: return it.sighter;
        case SeriesRole: return it.series;
        case ScoreTextRole:
            return it.decimal_tenths >= 0 ? format_tenths(it.decimal_tenths)
                                          : QStringLiteral("—");
        case DecimalRole: return it.decimal_tenths;
        case InnerTenRole: return it.inner_ten;
        case XRole: return it.located ? it.x_mm : std::numeric_limits<double>::quiet_NaN();
        case YRole: return it.located ? it.y_mm : std::numeric_limits<double>::quiet_NaN();
        case LocatedRole: return it.located;
        case StatusRole: return it.status;
        case ReasonRole: return it.reason;
        case UncertaintyRole: return it.uncertainty_mm;
        case ShotIdRole: return static_cast<qint64>(it.shot_id);
        case CorrectionsRole: return it.corrections;
        default: return {};
    }
}

QHash<int, QByteArray> ShotListModel::roleNames() const {
    return {{NumberRole, "number"},       {SighterRole, "sighter"},
            {SeriesRole, "series"},       {ScoreTextRole, "scoreText"},
            {DecimalRole, "decimalTenths"}, {InnerTenRole, "innerTen"},
            {XRole, "xMm"},               {YRole, "yMm"},
            {LocatedRole, "located"},     {StatusRole, "status"},
            {ReasonRole, "reason"},       {UncertaintyRole, "uncertaintyMm"},
            {ShotIdRole, "shotId"},       {CorrectionsRole, "corrections"}};
}

void ShotListModel::append(const pipeline::IngestResult& r, bool sighter) {
    Item it;
    it.shot_id = r.shot_id;
    it.number = r.shot_number;
    it.sighter = sighter;
    it.series = r.series_number;
    it.located = r.localization.status == locate::LocalizationStatus::Ok;
    if (it.located) {
        it.x_mm = r.localization.position.x_mm;
        it.y_mm = r.localization.position.y_mm;
        it.uncertainty_mm = r.localization.uncertainty_95_mm;
    }
    if (r.score) {
        it.decimal_tenths = r.score->decimal_tenths;
        it.inner_ten = r.score->inner_ten;
        it.status = r.range && r.range->boundary_uncertain ? QStringLiteral("BOUNDARY_UNCERTAIN")
                                                           : QStringLiteral("VALID");
    } else {
        it.status = QStringLiteral("INVALID");
    }
    if (r.status_reason) {
        it.reason = QString::fromStdString(*r.status_reason);
    }
    const int row = rowCount();
    beginInsertRows(QModelIndex(), row, row);
    items_.push_back(std::move(it));
    endInsertRows();
    emit countChanged();
}

void ShotListModel::applyCorrection(const session::EffectiveShot& shot) {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        Item& it = items_[i];
        if (it.shot_id != shot.shot_id) {
            continue;
        }
        const bool moved = shot.x_mm && shot.y_mm &&
                           (!it.located || *shot.x_mm != it.x_mm || *shot.y_mm != it.y_mm);
        it.located = shot.x_mm && shot.y_mm;
        if (it.located) {
            it.x_mm = *shot.x_mm;
            it.y_mm = *shot.y_mm;
        }
        if (moved) {
            it.uncertainty_mm = 0.0;  // measured by the referee, not by the target
        }
        it.decimal_tenths = shot.decimal_tenths ? *shot.decimal_tenths : -1;
        it.inner_ten = shot.inner_ten;
        it.status = QString::fromStdString(shot.validation_status);
        it.reason = shot.reason ? QString::fromStdString(*shot.reason) : QString();
        it.corrections = shot.correction_count;
        const QModelIndex index = this->index(static_cast<int>(i));
        emit dataChanged(index, index);
        return;
    }
}

void ShotListModel::clear() {
    beginResetModel();
    items_.clear();
    endResetModel();
    emit countChanged();
}

}  // namespace est::app
