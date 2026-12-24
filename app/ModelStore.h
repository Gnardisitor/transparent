#pragma once

#include "transparent/Model.h"

#include <QAbstractListModel>
#include <QCryptographicHash>
#include <QDir>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSaveFile>

#include <map>
#include <memory>

// The models the app offers, which of them are on disk, and downloading the rest
class ModelStore : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(qint64 installedBytes READ installedBytes NOTIFY changed)
    // Changes with any model, bind to it to call the functions below again
    Q_PROPERTY(int revision MEMBER revision_ NOTIFY changed)

public:
    enum Role {
        KeyRole = Qt::UserRole + 1,
        NameRole,
        SummaryRole,
        LicenseRole,
        TaskRole,
        BytesRole,
        InstalledRole,
        ProgressRole, // from 0 to 1 while downloading, otherwise -1
        ErrorRole,
        CustomRole,
    };

    explicit ModelStore(QObject* parent = nullptr);
    explicit ModelStore(const QDir& folder, const QUrl& source, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Empty when the model is not installed
    QString path(const QString& key) const;
    qint64 installedBytes() const;

    Q_INVOKABLE bool isInstalled(const QString& key) const { return !path(key).isEmpty(); }
    Q_INVOKABLE qint64 bytes(const QString& key) const;
    Q_INVOKABLE qreal progress(const QString& key) const;
    Q_INVOKABLE QString error(const QString& key) const;
    // Installed or offered models for a task: "segment", "upscale", and so on
    Q_INVOKABLE QStringList keysFor(const QString& task) const;
    Q_INVOKABLE QString name(const QString& key) const;

    Q_INVOKABLE void install(const QString& key);
    Q_INVOKABLE void cancel(const QString& key);
    Q_INVOKABLE void remove(const QString& key);
    // Copies a model file in, returns an error message or an empty string
    Q_INVOKABLE QString import(const QUrl& file);

signals:
    void changed();
    void finished(const QString& key, const QString& error);

private:
    struct Entry {
        QString key; // also the file name without its extension
        QString name;
        QString summary;
        QString license;
        QString task;
        qint64 bytes = 0;
        QByteArray sha256;
        bool custom = false;
        bool installed = false;
        QString error;
        qint64 received = 0;
        QPointer<QNetworkReply> reply;
    };

    void scan();
    int indexOf(const QString& key) const;
    void update(int row);
    void announce();
    QString fileFor(const Entry& entry) const;

    int revision_ = 0;
    QDir folder_;
    QUrl source_;
    QNetworkAccessManager network_;
    std::vector<Entry> entries_;
};
