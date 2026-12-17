import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import Qt.labs.platform 1.1 as Platform

import ComputerManager 1.0

// Export this device's identity and paired hosts to a passphrase-protected
// file, or import one so this device connects without a PIN.
GroupBox {
    id: credentialFileGroupBox
    padding: 12
    title: "<font color=\"skyblue\">" + qsTr("Credential File") + "</font>"
    font.pointSize: 12

    property bool exporting: true
    property url chosenFile

    Column {
        anchors.fill: parent
        spacing: 8

        Label {
            width: parent.width
            text: qsTr("Lets your other devices connect to your hosts without a PIN. Keep the file private: with its passphrase it grants full access to your PCs.")
            font.pointSize: 9
            wrapMode: Text.Wrap
        }

        Row {
            spacing: 10

            Button {
                id: exportCredentialButton
                text: qsTr("Export credential file…")
                onClicked: {
                    credentialFileGroupBox.exporting = true
                    credentialFileDialog.fileMode = Platform.FileDialog.SaveFile
                    credentialFileDialog.open()
                }
            }

            Button {
                id: importCredentialButton
                text: qsTr("Import credential file…")
                onClicked: {
                    credentialFileGroupBox.exporting = false
                    importWarningDialog.open()
                }
            }
        }
    }

    Platform.FileDialog {
        id: credentialFileDialog
        nameFilters: [ qsTr("Pheme credential file (*.pheme-cred)") ]
        defaultSuffix: "pheme-cred"
        onAccepted: {
            credentialFileGroupBox.chosenFile = credentialFileDialog.file
            passphraseDialog.open()
        }
    }

    NavigableMessageDialog {
        id: importWarningDialog
        standardButtons: Dialog.Ok | Dialog.Cancel
        text: qsTr("Importing replaces this device's identity. Hosts this device paired on its own will need to be paired again.")
        onAccepted: {
            credentialFileDialog.fileMode = Platform.FileDialog.OpenFile
            credentialFileDialog.open()
        }
    }

    NavigableDialog {
        id: passphraseDialog
        standardButtons: Dialog.Ok | Dialog.Cancel

        function isInputValid() {
            if (credentialFileGroupBox.exporting) {
                return passphraseField.text.length >= 8 && passphraseField.text === confirmField.text
            }
            return passphraseField.text.length > 0
        }

        function updateOkButton() {
            // standardButton() was added in Qt 5.10, so we must check for it first
            if (passphraseDialog.standardButton) {
                passphraseDialog.standardButton(Dialog.Ok).enabled = isInputValid()
            }
        }

        onOpened: {
            passphraseField.forceActiveFocus()
            updateOkButton()
        }

        onClosed: {
            passphraseField.clear()
            confirmField.clear()
        }

        onAccepted: {
            if (!isInputValid()) {
                return
            }

            var error = credentialFileGroupBox.exporting ?
                        ComputerManager.exportCredentialFile(credentialFileGroupBox.chosenFile, passphraseField.text) :
                        ComputerManager.importCredentialFile(credentialFileGroupBox.chosenFile, passphraseField.text)

            if (error) {
                credentialErrorDialog.text = error
                credentialErrorDialog.open()
            }
            else if (credentialFileGroupBox.exporting) {
                credentialDoneDialog.text = qsTr("Credential file saved.")
                credentialDoneDialog.open()
            }
            else {
                restartDialog.open()
            }
        }

        ColumnLayout {
            Label {
                text: credentialFileGroupBox.exporting ?
                          qsTr("Choose a passphrase (at least 8 characters). You will need it on every device you import the file on.") :
                          qsTr("Enter the passphrase of the credential file.")
                wrapMode: Text.Wrap
                Layout.maximumWidth: 400
            }

            TextField {
                id: passphraseField
                echoMode: TextInput.Password
                placeholderText: qsTr("Passphrase")
                Layout.fillWidth: true
                onTextChanged: passphraseDialog.updateOkButton()
                Keys.onReturnPressed: passphraseDialog.accept()
                Keys.onEnterPressed: passphraseDialog.accept()
            }

            TextField {
                id: confirmField
                visible: credentialFileGroupBox.exporting
                echoMode: TextInput.Password
                placeholderText: qsTr("Confirm passphrase")
                Layout.fillWidth: true
                onTextChanged: passphraseDialog.updateOkButton()
                Keys.onReturnPressed: passphraseDialog.accept()
                Keys.onEnterPressed: passphraseDialog.accept()
            }
        }
    }

    ErrorMessageDialog {
        id: credentialErrorDialog
    }

    NavigableMessageDialog {
        id: credentialDoneDialog
        standardButtons: Dialog.Ok
    }

    NavigableMessageDialog {
        id: restartDialog
        standardButtons: Dialog.Yes | Dialog.No
        text: qsTr("Credentials imported. Restart Pheme to use them. Quit now?")
        onAccepted: Qt.quit()
    }
}
