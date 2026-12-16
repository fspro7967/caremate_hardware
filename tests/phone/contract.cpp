#include "phone_protocol.h"
#include "board_reminder.h"
#include "device_link.h"
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"failed line %d: %s\n",__LINE__,#x); return 1; } } while (0)

class Host : public DeviceLink {
public:
    bool isUp() const override { return true; }
    bool send(const QString &, const QJsonObject &) override { return false; }
    void receive(const std::string &s) {
        for (size_t i = 0; i < s.size(); i += 20)
            feed(QByteArray::fromStdString(s.substr(i,20)));
    }
};

int main() {
    PhoneProtocol board;
    board.device = "YB-1234";
    auto write = [&](const QByteArray &data) {
        int updates = 0;
        for (char c : data) updates += board.feed(c, 100);
        return updates;
    };
    Host host;
    QString topic;
    QJsonObject payload;
    QObject::connect(&host, &DeviceLink::received, [&](QString t, QJsonObject p) {
        topic = t;
        payload = p;
    });
    const qint64 id = 12000000881LL, ts = 1797344781000LL;
    QVariantMap row{{"occurrenceId", id},{"state","notified"},{"title","测试\n提醒"},{"dueTs",ts}};
    auto reminder = [&](QString state, QString device = "YB-1234") {
        row["state"] = state;
        auto r = BoardReminder::select({row},board.active);
        return DeviceLink::encodeLine("home/reminder/" + device, {{"occurrence_id",r.id},
            {"title",r.title},{"state",r.state},{"due_ts",r.due},{"light_color","yellow"}});
    };
    CHECK(!write(reminder("notified","other")));
    CHECK(write(reminder("notified")) == 1 && board.display.color == LedColor::Yellow);
    CHECK(board.ack(false,101).empty());
    CHECK(!write(DeviceLink::encodeLine("home/host/heartbeat", {{"ts",ts}})));
    host.receive(board.ack(false,110));
    CHECK(topic == "home/ack/YB-1234" && payload["occurrence_id"].toInteger() == id);
    CHECK(payload["action"] == "confirm" && payload["ts"].toInteger() == ts+10);
    host.receive(board.ack(true,111));
    CHECK(payload["action"] == "snooze");
    CHECK(write(reminder("snoozed")) && board.display.mode == LedMode::Breath);
    CHECK(write(reminder("escalated")) && board.display.color == LedColor::Red);
    CHECK(board.ack(false,15100).empty());
    CHECK(write(reminder("confirmed")) && board.display.color == LedColor::Green);
    CHECK(board.ack(false,120).empty());
    CHECK(write(QByteArray(4097,'x') + reminder("notified") + "bad\n" + reminder("notified")) == 1);
    CHECK(write(reminder("missed")) && board.display.color == LedColor::Red && !board.active);
    host.receive(board.presence({true,true,false,47,63},150));
    CHECK(topic == "home/sensor/presence" && payload["present"].toBool() && !payload["moving"].toBool());
    CHECK(payload["dist_cm"].toInt() == 47 && payload["still_s"].toInt() == 63);
    host.receive(board.presence({true,false,false,-1,0},160));
    CHECK(payload["present"].isBool() && !payload["present"].toBool());
    CHECK(board.presence({true,true,false,80,0},15100).empty());
    std::puts("PASS Qt DeviceLink <-> S3 PhoneProtocol");
}
