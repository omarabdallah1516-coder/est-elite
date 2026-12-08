#include "est/device/station_service.hpp"

#include <exception>

namespace est::device {

StationService::StationService(data::Database& db, LinkOptions link_options, QObject* parent)
    : QObject(parent), db_(db), link_(std::move(link_options)) {
    connect(&link_, &TargetLink::helloReceived, this, &StationService::onHello);
    connect(&link_, &TargetLink::shotReceived, this, &StationService::onShot);
    connect(&link_, &TargetLink::problem, this, &StationService::problem);
}

void StationService::setSession(SessionSetup setup) {
    session_ = std::move(setup);
    // Shots held on the target while no session was set can now be stored.
    link_.sendCommand(proto::CommandCode::ResendUnacked);
}

void StationService::clearSession() { session_.reset(); }

void StationService::setSighter(bool sighter) {
    if (session_) {
        session_->sighter = sighter;
    }
}

void StationService::onHello(const proto::Hello& hello) {
    try {
        device_id_ = pipeline::register_device(db_, hello);
        device_kind_ = hello.kind;
        emit deviceRegistered(*device_id_, hello);
    } catch (const std::exception& e) {
        device_id_.reset();
        device_kind_.reset();
        emit problem(QStringLiteral("device '%1' not registered: %2")
                         .arg(QString::fromStdString(hello.device_id),
                              QString::fromStdString(e.what())));
    }
}

void StationService::reject(std::uint32_t sequence, const QString& reason) {
    ++rejected_;
    emit shotRejected(sequence, reason);
}

void StationService::onShot(std::uint32_t sequence, const proto::ShotEvent& event,
                            const std::vector<std::uint8_t>& payload) {
    if (!device_id_ || !device_kind_) {
        reject(sequence, QStringLiteral("device is not registered"));
        return;
    }
    if (!session_) {
        reject(sequence, QStringLiteral("no active session; the target keeps the shot"));
        return;
    }
    pipeline::IngestContext ctx;
    ctx.session_id = session_->session_id;
    ctx.device_id = *device_id_;
    ctx.device_kind = *device_kind_;
    ctx.layout = session_->layout;
    ctx.localization = session_->localization;
    ctx.target = session_->target;
    ctx.sighter = session_->sighter;
    ctx.fallback_temperature_c = session_->fallback_temperature_c;

    pipeline::IngestResult result;
    try {
        result = pipeline::ingest_shot(db_, ctx, sequence, event, payload);
    } catch (const std::exception& e) {
        reject(sequence, QStringLiteral("not stored: %1").arg(QString::fromStdString(e.what())));
        return;
    }

    switch (result.outcome) {
    case pipeline::IngestOutcome::Stored:
        ++stored_;
        link_.sendAck(sequence);
        emit shotStored(result);
        return;
    case pipeline::IngestOutcome::Duplicate:
        ++duplicates_;
        link_.sendAck(sequence);
        return;
    case pipeline::IngestOutcome::Conflict:
        reject(sequence, QStringLiteral("sequence %1 was already used for a different event; "
                                        "the target's counter may have been reset")
                             .arg(sequence));
        return;
    }
}

}  // namespace est::device
