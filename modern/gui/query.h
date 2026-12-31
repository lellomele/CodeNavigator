#pragma once
#include <QJsonObject>
#include <QProcess>
#include <functional>

// One active request per view. Retired processes can never publish into a newer view.
class Query : public QObject {
  public:
    using Callback = std::function<void(const QJsonObject &, const QString &)>;
    void start(const QString &program, const QStringList &args, Callback callback);
    void cancel();
    bool busy() const { return current != nullptr; }
    ~Query() override;

  private:
    QProcess *current = nullptr;
};
