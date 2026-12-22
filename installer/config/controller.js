function Controller()
{
    // can't use component!
    installer.setDefaultPageVisible(QInstaller.ComponentSelection,false)
    installer.finishButtonClicked.connect(this, Controller.prototype.onInstallationFinished)
//    installer.cancelMetaInfoJob()
}

Controller.prototype.IntroductionPageCallback = function()
{
//    gui.clickButton(buttons.NextButton);
    var widget = gui.currentPageWidget()
    if (installer.isUninstaller()) {
        var buttonManager = gui.findChild(widget,"PackageManagerRadioButton")
        var buttonUpdater = gui.findChild(widget,"UpdaterRadioButton")
        buttonManager.setVisible(false)
        buttonUpdater.setVisible(false)
    }
}

Controller.prototype.TargetDirectoryPageCallback = function()
{
    var widget = gui.currentPageWidget()
    widget.TargetDirectoryLineEdit.setEnabled(true)
    widget.BrowseDirectoryButton.setEnabled(true)
}

Controller.prototype.onInstallationFinished = function ()
{

    if ((installer.isInstaller() || installer.isUpdater()) && installer.status === QInstaller.Success) {
        if (systemInfo.kernelType === "linux") {
            installer.executeDetached("@TargetDir@/bin/MistBridge");
        } else if (systemInfo.kernelType === "winnt") {
            installer.executeDetached("@TargetDir@/MistBridge.exe");
        } else if (systemInfo.kernelType === "darwin") {
            installer.executeDetached("@TargetDir@/MistBridge.app/Contents/MacOS/MistBridge");
        }

       // if (installer.value("UILanguage") === "zh_CN") {
       //     QDesktopServices.openUrl("file:///" + installer.value("TargetDir") + "/README.html");
       // }
    }

}

//Controller.prototype.onUninstallationFinished = function ()
//{
//    try {
//        if (installer.isUninstaller()) {
//            QDesktopServices.openUrl("https://tlslink.com");
//        }
//    } catch(e) {
//        console.log(e);
//    }
//}
