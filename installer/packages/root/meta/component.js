function Component()
{
    // 更新和卸载沿用已安装的目录，不能再次追加 MistBridge 子目录。
    if (!installer.isInstaller()) {
        component.addStopProcessForUpdateRequest("MistBridge");
        return;
    }

    if (systemInfo.kernelType === "darwin") {
        installer.setValue("TargetDir", installer.value("HomeDir") + "/");
    }
    // end with "/" in config.xml
    var targetDir = installer.value("TargetDir");
    var uninstaller = installer.value("MaintenanceToolName");

    if (systemInfo.kernelType === "linux") {
        installer.setValue("TargetDir", targetDir + "mistbridge");
        uninstaller = installer.value("TargetDir") + "/" + uninstaller;

    } else if (systemInfo.kernelType === "winnt") {
        installer.setValue("TargetDir", targetDir + "MistBridge");
        uninstaller = installer.value("TargetDir") + "/" + uninstaller + ".exe";

        console.log("csc_ui running status: " + installer.isProcessRunning("csc_ui"))

        // request when component really installing
        if (installer.isProcessRunning("csc_ui")) {
            component.addStopProcessForUpdateRequest("csc_ui");
        }
    } else if (systemInfo.kernelType === "darwin") {
        installer.setValue("TargetDir", targetDir + "MistBridge");
        uninstaller = installer.value("TargetDir") + "/" + uninstaller + ".app/Contents/MacOS/uninstall";
    }

    // kill self when install and uninstall
    if (installer.isProcessRunning("MistBridge")) {
        component.addStopProcessForUpdateRequest("MistBridge");
    }

    if (installer.isInstaller()) {
        if (installer.fileExists(uninstaller)) {
            installer.execute(uninstaller);
        }
    }
}

Component.prototype.createOperations = function()
{
    if (systemInfo.kernelType === "linux") {
        installer.gainAdminRights()

        // default call createOperationsForArchive and then createOperationsForPath
        // The default implementation is recursively creating Copy and Mkdir operations for all files and folders within path.
        component.createOperations();

        // 旧安装升级时沿用原目录，桌面入口必须指向实际安装位置。
        component.addOperation("Replace", "@TargetDir@/mistbridge.desktop", "/opt/mistbridge/", "@TargetDir@/", "string");
        component.addOperation("Copy", "@TargetDir@/mistbridge.desktop", "/usr/share/applications/mistbridge.desktop");

        // install and start the service or stop and remove the service
        component.addElevatedOperation("Execute", "@TargetDir@/bin/vpnagent","install",
                                "UNDOEXECUTE","@TargetDir@/bin/vpnagent","uninstall");
    } else if (systemInfo.kernelType === "winnt") {
        installer.gainAdminRights()

        component.createOperations();

        // https://forum.qt.io/topic/87431/how-could-we-detect-users-vcredist-installed-when-using-qt-installer-framework/4
        // https://doc.qt.io/qtinstallerframework/scripting-systeminfo.html#buildCpuArchitecture-prop
        if (systemInfo.currentCpuArchitecture === "x86_64") {
            component.addElevatedOperation("Execute", "{0,3010,1638,5100}", "@TargetDir@/vc_redist.x64.exe", "/norestart", "/q");
        } else {
            component.addElevatedOperation("Execute", "{0,3010,1638,5100}", "@TargetDir@/vc_redist.arm64.exe", "/norestart", "/q"); 
        }

        //开始菜单快捷方式
        component.addOperation("CreateShortcut",
                               "@TargetDir@/MistBridge.exe",
                               "@StartMenuDir@/MistBridge.lnk",
                               "workingDirectory=@TargetDir@");

        //桌面快捷方式
        component.addOperation("CreateShortcut",
                               "@TargetDir@/MistBridge.exe",
                               "@DesktopDir@/MistBridge.lnk",
                               "workingDirectory=@TargetDir@");


        component.addElevatedOperation("Execute", "@TargetDir@/vpnagent.exe","install",
                                "UNDOEXECUTE","@TargetDir@/vpnagent.exe","uninstall");
    } else if (systemInfo.kernelType === "darwin") {
        component.createOperations();
        component.addOperation("CreateLink", "@ApplicationsDir@/MistBridge.app", "@TargetDir@/MistBridge.app");

        if (installer.gainAdminRights()) {
            // 旧版或本机开发服务仍占用 sslcon 时，先撤销原注册，避免新服务无法启动。
            var plist = "/Library/LaunchDaemons/sslcon.plist";
            if (installer.fileExists(plist)) {
                var result = installer.execute("/usr/bin/plutil", ["-extract", "ProgramArguments.0", "raw", "-o", "-", plist]);
                if (result && /(?:\/(?:AnyLink|MistBridge)\.app\/Contents\/MacOS\/vpnagent|^\/Library\/PrivilegedHelperTools\/pro\.mistbridge\.vpnagent)\s*$/.test(result[0])) {
                    component.addElevatedOperation("Execute", "@TargetDir@/MistBridge.app/Contents/MacOS/vpnagent", "uninstall");
                }
            }
            component.addElevatedOperation("Execute", "@TargetDir@/MistBridge.app/Contents/MacOS/vpnagent","install",
                                    "UNDOEXECUTE","@TargetDir@/MistBridge.app/Contents/MacOS/vpnagent","uninstall");
            installer.dropAdminRights()
        }
    }
}

