#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QSettings>

#include <functional>

// A client identity plus the hosts it is paired with, as carried by a
// passphrase-encrypted .pheme-cred file.
struct CredentialBundle {
    QString uniqueId;
    QByteArray certificatePem;
    QByteArray privateKeyPem;
    QList<QByteArray> hostsIni; // each: one NvComputer serialized into an INI-format QSettings file
};

namespace CredentialFile {
    enum class Error { None, NotACredentialFile, UnsupportedVersion, WrongPassphraseOrDamaged, BadPayload };

    QByteArray write(const CredentialBundle& bundle, const QString& passphrase);
    Error read(const QByteArray& fileData, const QString& passphrase, CredentialBundle& out);
    QString errorText(Error e);

    // True if the PEM certificate and private key parse and belong together
    bool identityIsValid(const QByteArray& certPem, const QByteArray& keyPem);

    // Round-trips settings through INI text, so hosts travel exactly as QSettings stores them.
    // settingsToIni returns empty on failure; iniToSettings returns false on failure.
    QByteArray settingsToIni(const std::function<void(QSettings&)>& write);
    bool iniToSettings(const QByteArray& ini, const std::function<void(QSettings&)>& read);
}
