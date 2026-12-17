#include <QtTest>
#include <QJsonDocument>
#include <QJsonObject>

#include "credentialfile.h"

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/buffer.h>

class TestCredentialFile : public QObject
{
    Q_OBJECT

private:
    static CredentialBundle fixture()
    {
        CredentialBundle b;
        b.uniqueId = "0123456789ABCDEF";
        b.certificatePem = "-----BEGIN CERTIFICATE-----\nabc\n-----END CERTIFICATE-----\n";
        b.privateKeyPem = "-----BEGIN PRIVATE KEY-----\nxyz\n-----END PRIVATE KEY-----\n";
        b.hostsIni = { "[General]\nhostname=PC1\nuuid=U1\n", "[General]\nhostname=PC2\nuuid=U2\n" };
        return b;
    }

    static QByteArray withField(const QByteArray& file, const QString& key, const QJsonValue& value)
    {
        QJsonObject obj = QJsonDocument::fromJson(file).object();
        obj[key] = value;
        return QJsonDocument(obj).toJson();
    }


    // A fresh RSA key (PKCS#8 PEM, as IdentityManager writes it) and a self-signed cert for it
    static void makeIdentity(QByteArray& certPem, QByteArray& keyPem)
    {
        EVP_PKEY* pkey = EVP_RSA_gen(2048);
        X509* cert = X509_new();
        X509_set_version(cert, 2);
        ASN1_INTEGER_set(X509_get_serialNumber(cert), 1);
        X509_gmtime_adj(X509_getm_notBefore(cert), 0);
        X509_gmtime_adj(X509_getm_notAfter(cert), 3600);
        X509_set_pubkey(cert, pkey);
        X509_NAME_add_entry_by_txt(X509_get_subject_name(cert), "CN", MBSTRING_ASC,
                                   reinterpret_cast<const unsigned char*>("Test"), -1, -1, 0);
        X509_set_issuer_name(cert, X509_get_subject_name(cert));
        X509_sign(cert, pkey, EVP_sha256());

        BIO* bio = BIO_new(BIO_s_mem());
        PEM_write_bio_X509(bio, cert);
        BUF_MEM* mem;
        BIO_get_mem_ptr(bio, &mem);
        certPem = QByteArray(mem->data, int(mem->length));
        BIO_free(bio);

        bio = BIO_new(BIO_s_mem());
        PEM_write_bio_PrivateKey(bio, pkey, nullptr, nullptr, 0, nullptr, nullptr);
        BIO_get_mem_ptr(bio, &mem);
        keyPem = QByteArray(mem->data, int(mem->length));
        BIO_free(bio);

        X509_free(cert);
        EVP_PKEY_free(pkey);
    }

private slots:
    void identityMatchingPairIsValid()
    {
        QByteArray cert, key;
        makeIdentity(cert, key);
        QVERIFY(key.startsWith("-----BEGIN PRIVATE KEY-----"));
        QVERIFY(CredentialFile::identityIsValid(cert, key));
    }

    void identityMismatchedPairIsInvalid()
    {
        QByteArray certA, keyA, certB, keyB;
        makeIdentity(certA, keyA);
        makeIdentity(certB, keyB);
        QVERIFY(!CredentialFile::identityIsValid(certA, keyB));
    }

    void identityGarbageIsInvalid()
    {
        QVERIFY(!CredentialFile::identityIsValid(fixture().certificatePem, fixture().privateKeyPem));
        QVERIFY(!CredentialFile::identityIsValid(QByteArray(), QByteArray()));
    }

    void hostIniRoundTrip()
    {
        // Same value types NvComputer stores: strings, ints, a byte-array MAC and a PEM cert
        QByteArray ini = CredentialFile::settingsToIni([](QSettings& s) {
            s.setValue("hostname", "WOW-VM");
            s.setValue("localport", 48100);
            s.setValue("mac", QByteArray::fromHex("001122aabbcc"));
            s.setValue("srvcert", QByteArray("-----BEGIN CERTIFICATE-----\nabc\n-----END CERTIFICATE-----\n"));
        });
        QVERIFY(!ini.isEmpty());

        QString hostname;
        int port = 0;
        QByteArray mac, cert;
        QVERIFY(CredentialFile::iniToSettings(ini, [&](QSettings& s) {
            hostname = s.value("hostname").toString();
            port = s.value("localport").toInt();
            mac = s.value("mac").toByteArray();
            cert = s.value("srvcert").toByteArray();
        }));
        QCOMPARE(hostname, QString("WOW-VM"));
        QCOMPARE(port, 48100);
        QCOMPARE(mac, QByteArray::fromHex("001122aabbcc"));
        QCOMPARE(cert, QByteArray("-----BEGIN CERTIFICATE-----\nabc\n-----END CERTIFICATE-----\n"));
    }

    void roundTrip()
    {
        CredentialBundle b = fixture(), out;
        QCOMPARE(CredentialFile::read(CredentialFile::write(b, "correct horse"), "correct horse", out),
                 CredentialFile::Error::None);
        QCOMPARE(out.uniqueId, b.uniqueId);
        QCOMPARE(out.certificatePem, b.certificatePem);
        QCOMPARE(out.privateKeyPem, b.privateKeyPem);
        QCOMPARE(out.hostsIni, b.hostsIni);
    }

    void wrongPassphrase()
    {
        CredentialBundle out;
        QCOMPARE(CredentialFile::read(CredentialFile::write(fixture(), "correct horse"), "wrong horse", out),
                 CredentialFile::Error::WrongPassphraseOrDamaged);
    }

    void tamperedCiphertext()
    {
        QByteArray file = CredentialFile::write(fixture(), "correct horse");
        QByteArray ct = QByteArray::fromBase64(QJsonDocument::fromJson(file).object()["ciphertext"].toString().toLatin1());
        QVERIFY(!ct.isEmpty());
        ct[0] = char(ct[0] ^ 0x01);
        file = withField(file, "ciphertext", QString::fromLatin1(ct.toBase64()));
        CredentialBundle out;
        QCOMPARE(CredentialFile::read(file, "correct horse", out), CredentialFile::Error::WrongPassphraseOrDamaged);
    }

    void truncated()
    {
        CredentialBundle out;
        QCOMPARE(CredentialFile::read(CredentialFile::write(fixture(), "correct horse").left(40), "correct horse", out),
                 CredentialFile::Error::NotACredentialFile);
    }

    void notJson()
    {
        CredentialBundle out;
        QCOMPARE(CredentialFile::read("hello world", "correct horse", out), CredentialFile::Error::NotACredentialFile);
    }

    void wrongMagic()
    {
        QByteArray file = withField(CredentialFile::write(fixture(), "correct horse"), "format", "other");
        CredentialBundle out;
        QCOMPARE(CredentialFile::read(file, "correct horse", out), CredentialFile::Error::NotACredentialFile);
    }

    void newerVersion()
    {
        QByteArray file = withField(CredentialFile::write(fixture(), "correct horse"), "version", 2);
        CredentialBundle out;
        QCOMPARE(CredentialFile::read(file, "correct horse", out), CredentialFile::Error::UnsupportedVersion);
    }

    void hugeIterationsRejected()
    {
        // A crafted file must not make the KDF run for minutes
        QByteArray file = withField(CredentialFile::write(fixture(), "correct horse"), "iterations", 2000000000);
        CredentialBundle out;
        QCOMPARE(CredentialFile::read(file, "correct horse", out), CredentialFile::Error::NotACredentialFile);
    }

    void saltAndNonceRandom()
    {
        QByteArray a = CredentialFile::write(fixture(), "correct horse");
        QByteArray b = CredentialFile::write(fixture(), "correct horse");
        QVERIFY(a != b);
        QVERIFY(QJsonDocument::fromJson(a).object()["salt"] != QJsonDocument::fromJson(b).object()["salt"]);
    }

    void noSecretsInClear()
    {
        QByteArray file = CredentialFile::write(fixture(), "correct horse");
        QVERIFY(!file.contains("0123456789ABCDEF"));
        QVERIFY(!file.contains("xyz"));
        QVERIFY(!file.contains("PC1"));
    }
};

QTEST_GUILESS_MAIN(TestCredentialFile)
#include "tst_credentialfile.moc"
