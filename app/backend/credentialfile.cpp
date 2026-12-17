#include "credentialfile.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QTemporaryDir>

#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/rand.h>

namespace {

const char* const kFormat = "pheme-cred";
const int kVersion = 1;
const char* const kKdf = "pbkdf2-sha256";
const int kIterations = 600000;
const int kSaltLen = 16;
const int kNonceLen = 12;
const int kTagLen = 16;
const int kKeyLen = 32;
const QByteArray kAad = QByteArrayLiteral("pheme-cred-v1");

bool deriveKey(const QString& passphrase, const QByteArray& salt, int iterations, unsigned char* key)
{
    QByteArray pass = passphrase.toUtf8();
    bool ok = PKCS5_PBKDF2_HMAC(pass.constData(), pass.size(),
                                reinterpret_cast<const unsigned char*>(salt.constData()), salt.size(),
                                iterations, EVP_sha256(), kKeyLen, key) == 1;
    OPENSSL_cleanse(pass.data(), pass.size());
    return ok;
}

// AES-256-GCM. Returns false on any failure, including tag mismatch when decrypting.
bool gcm(bool encrypt, const unsigned char* key, const QByteArray& nonce,
         const QByteArray& in, QByteArray& out, QByteArray& tag)
{
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (ctx == nullptr) {
        return false;
    }

    bool ok = false;
    int len = 0;
    out.resize(in.size());
    auto outPtr = reinterpret_cast<unsigned char*>(out.data());
    auto init = encrypt ? EVP_EncryptInit_ex : EVP_DecryptInit_ex;
    auto update = encrypt ? EVP_EncryptUpdate : EVP_DecryptUpdate;

    if (init(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, nonce.size(), nullptr) != 1 ||
            init(ctx, nullptr, nullptr, key, reinterpret_cast<const unsigned char*>(nonce.constData())) != 1 ||
            update(ctx, nullptr, &len, reinterpret_cast<const unsigned char*>(kAad.constData()), kAad.size()) != 1 ||
            update(ctx, outPtr, &len, reinterpret_cast<const unsigned char*>(in.constData()), in.size()) != 1) {
        goto done;
    }

    if (encrypt) {
        int finalLen = 0;
        tag.resize(kTagLen);
        ok = EVP_EncryptFinal_ex(ctx, outPtr + len, &finalLen) == 1 &&
             EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, kTagLen, tag.data()) == 1;
    }
    else {
        int finalLen = 0;
        ok = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, tag.size(), tag.data()) == 1 &&
             EVP_DecryptFinal_ex(ctx, outPtr + len, &finalLen) == 1;
    }

done:
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        OPENSSL_cleanse(out.data(), out.size());
        out.clear();
    }
    return ok;
}

QByteArray decodeField(const QJsonObject& obj, const char* name)
{
    QJsonValue v = obj.value(QLatin1String(name));
    return v.isString() ? QByteArray::fromBase64(v.toString().toLatin1()) : QByteArray();
}

}

QByteArray CredentialFile::write(const CredentialBundle& bundle, const QString& passphrase)
{
    QJsonArray hosts;
    for (const QByteArray& host : bundle.hostsIni) {
        hosts.append(QString::fromLatin1(host.toBase64()));
    }

    QJsonObject payload;
    payload["version"] = kVersion;
    payload["uniqueid"] = bundle.uniqueId;
    payload["certificate"] = QString::fromLatin1(bundle.certificatePem.toBase64());
    payload["key"] = QString::fromLatin1(bundle.privateKeyPem.toBase64());
    payload["hosts"] = hosts;
    QByteArray plaintext = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    QByteArray salt(kSaltLen, 0), nonce(kNonceLen, 0);
    if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), kSaltLen) != 1 ||
            RAND_bytes(reinterpret_cast<unsigned char*>(nonce.data()), kNonceLen) != 1) {
        OPENSSL_cleanse(plaintext.data(), plaintext.size());
        return QByteArray();
    }

    unsigned char key[kKeyLen];
    QByteArray ciphertext, tag;
    bool ok = deriveKey(passphrase, salt, kIterations, key) &&
              gcm(true, key, nonce, plaintext, ciphertext, tag);
    OPENSSL_cleanse(key, sizeof(key));
    OPENSSL_cleanse(plaintext.data(), plaintext.size());
    if (!ok) {
        return QByteArray();
    }

    QJsonObject file;
    file["format"] = QLatin1String(kFormat);
    file["version"] = kVersion;
    file["kdf"] = QLatin1String(kKdf);
    file["iterations"] = kIterations;
    file["salt"] = QString::fromLatin1(salt.toBase64());
    file["nonce"] = QString::fromLatin1(nonce.toBase64());
    file["ciphertext"] = QString::fromLatin1(ciphertext.toBase64());
    file["tag"] = QString::fromLatin1(tag.toBase64());
    return QJsonDocument(file).toJson(QJsonDocument::Indented);
}

CredentialFile::Error CredentialFile::read(const QByteArray& fileData, const QString& passphrase, CredentialBundle& out)
{
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(fileData, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return Error::NotACredentialFile;
    }

    QJsonObject file = doc.object();
    if (file.value("format").toString() != QLatin1String(kFormat) || !file.value("version").isDouble()) {
        return Error::NotACredentialFile;
    }
    if (file.value("version").toInt() > kVersion) {
        return Error::UnsupportedVersion;
    }

    QByteArray salt = decodeField(file, "salt");
    QByteArray nonce = decodeField(file, "nonce");
    QByteArray tag = decodeField(file, "tag");
    QByteArray ciphertext = decodeField(file, "ciphertext");
    int iterations = file.value("iterations").toInt();
    if (file.value("kdf").toString() != QLatin1String(kKdf) || iterations != kIterations ||
            salt.size() != kSaltLen || nonce.size() != kNonceLen || tag.size() != kTagLen || ciphertext.isEmpty()) {
        return Error::NotACredentialFile;
    }

    unsigned char key[kKeyLen];
    QByteArray plaintext;
    bool ok = deriveKey(passphrase, salt, iterations, key) &&
              gcm(false, key, nonce, ciphertext, plaintext, tag);
    OPENSSL_cleanse(key, sizeof(key));
    if (!ok) {
        return Error::WrongPassphraseOrDamaged;
    }

    QJsonDocument payloadDoc = QJsonDocument::fromJson(plaintext, &parseError);
    OPENSSL_cleanse(plaintext.data(), plaintext.size());
    if (parseError.error != QJsonParseError::NoError || !payloadDoc.isObject()) {
        return Error::BadPayload;
    }

    QJsonObject payload = payloadDoc.object();
    CredentialBundle bundle;
    bundle.uniqueId = payload.value("uniqueid").toString();
    bundle.certificatePem = decodeField(payload, "certificate");
    bundle.privateKeyPem = decodeField(payload, "key");
    for (const QJsonValue& host : payload.value("hosts").toArray()) {
        bundle.hostsIni.append(QByteArray::fromBase64(host.toString().toLatin1()));
    }
    if (bundle.uniqueId.isEmpty() || bundle.certificatePem.isEmpty() || bundle.privateKeyPem.isEmpty()) {
        return Error::BadPayload;
    }

    out = bundle;
    return Error::None;
}

QString CredentialFile::errorText(Error e)
{
    switch (e) {
    case Error::None:
        return QString();
    case Error::NotACredentialFile:
        return QCoreApplication::translate("CredentialFile", "This is not a Pheme credential file.");
    case Error::UnsupportedVersion:
        return QCoreApplication::translate("CredentialFile", "This credential file was made by a newer version of Pheme.");
    case Error::WrongPassphraseOrDamaged:
        return QCoreApplication::translate("CredentialFile", "Wrong passphrase or damaged file.");
    case Error::BadPayload:
        return QCoreApplication::translate("CredentialFile", "The credential file is incomplete.");
    }
    return QString();
}

bool CredentialFile::identityIsValid(const QByteArray& certPem, const QByteArray& keyPem)
{
    if (certPem.isEmpty() || keyPem.isEmpty()) {
        return false;
    }

    // Parse with OpenSSL like IdentityManager does: QSslKey on some Qt 5 backends rejects PKCS#8
    BIO* certBio = BIO_new_mem_buf(certPem.constData(), certPem.size());
    BIO* keyBio = BIO_new_mem_buf(keyPem.constData(), keyPem.size());
    X509* cert = certBio ? PEM_read_bio_X509(certBio, nullptr, nullptr, nullptr) : nullptr;
    EVP_PKEY* key = keyBio ? PEM_read_bio_PrivateKey(keyBio, nullptr, nullptr, nullptr) : nullptr;

    bool valid = cert != nullptr && key != nullptr && X509_check_private_key(cert, key) == 1;

    EVP_PKEY_free(key);
    X509_free(cert);
    BIO_free(keyBio);
    BIO_free(certBio);
    ERR_clear_error();
    return valid;
}

QByteArray CredentialFile::settingsToIni(const std::function<void(QSettings&)>& write)
{
    // A QTemporaryFile stays locked on Windows, so QSettings could not replace it;
    // use a plain file inside a private temporary directory instead
    QTemporaryDir dir;
    if (!dir.isValid()) {
        return QByteArray();
    }
    const QString path = dir.filePath("host.ini");
    {
        QSettings settings(path, QSettings::IniFormat);
        write(settings);
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            return QByteArray();
        }
    }
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool CredentialFile::iniToSettings(const QByteArray& ini, const std::function<void(QSettings&)>& read)
{
    QTemporaryDir dir;
    if (!dir.isValid()) {
        return false;
    }
    const QString path = dir.filePath("host.ini");
    {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(ini) != ini.size()) {
            return false;
        }
    }
    QSettings settings(path, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        return false;
    }
    read(settings);
    return true;
}
