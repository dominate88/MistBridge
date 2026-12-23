package vpnc

import (
	"os"
	"strings"
	"testing"

	"sslcon/base"
	"sslcon/session"
)

func TestStaticSplitRoutes(t *testing.T) {
	// 用隔离的命令目录记录实际参数，测试不能接触系统路由和 DNS。
	dir := t.TempDir()
	if err := os.Symlink("/bin/sh", dir+"/sh"); err != nil {
		t.Fatal(err)
	}
	for _, name := range []string{"route", "scutil"} {
		if err := os.WriteFile(dir+"/"+name, []byte("#!/bin/sh\necho "+name+" \"$@\" >> \"$LOG\"\n[ \"$3\" != \"$FAIL_DST\" ]\n"), 0700); err != nil {
			t.Fatal(err)
		}
	}
	t.Setenv("PATH", dir)
	old := base.LocalInterface.Gateway
	defer func() { base.LocalInterface.Gateway = old }()
	base.LocalInterface.Gateway = "10.0.0.1"
	// 模拟另一个 VPN 已占用默认出口，网关未命中时不改写认证连接。
	for _, tc := range []struct {
		server  string
		fail    bool
		protect bool
	}{
		{"203.0.113.1", false, false},
		{"203.0.113.1", true, false},
		{"192.0.2.1", false, true},
	} {
		s := &session.ConnSession{TunName: "utun7", ServerAddress: tc.server, VPNAddress: "10.1.1.2",
			SplitInclude: []string{"192.0.0.0/8"}, DNS: []string{"10.1.1.53"},
			// 排除域名仍由原有 VPN 解析，不应多安装 DNS 路由或运行 scutil。
			DynamicSplitExcludeDomains: []string{"openai.com", "chatgpt.com"}}
		t.Setenv("LOG", t.TempDir()+"/commands")
		t.Setenv("FAIL_DST", "192.168.0.0/16")
		if tc.fail {
			s.SplitExclude = []string{"192.168.0.0/16"}
		}
		if err := s.NormalizeRoutes(); err != nil {
			t.Fatal(err)
		}
		if err := SetRoutes(s); (err != nil) != tc.fail {
			t.Fatalf("unexpected route result: %v", err)
		}
		ResetRoutes(s)
		want := "route add -net 192.0.0.0/8 -interface utun7\n"
		if tc.fail {
			want += "route add -net 192.168.0.0/16 10.0.0.1\n"
		}
		want += "route delete -net 192.0.0.0/8 -interface utun7\n"
		if tc.protect {
			want = "route add -host 192.0.2.1 10.0.0.1\n" + want + "route delete -host 192.0.2.1 10.0.0.1\n"
		}
		if got, err := os.ReadFile(os.Getenv("LOG")); err != nil || string(got) != want {
			t.Fatalf("unexpected commands: %s %v", got, err)
		}
	}
}

// 两个隧道并存时，只有网关指定的域名应使用 MistBridge 的解析器。
func TestScopedDNS(t *testing.T) {
	s := &session.ConnSession{TunName: "utun8", VPNAddress: "10.1.1.2", DNS: []string{"10.1.1.53"},
		SplitInclude: []string{"192.0.0.0/8"}, DynamicSplitIncludeDomains: []string{"*.Corp.Example", "", ".internal.example.", " "},
		DynamicSplitExcludeDomains: []string{"example.org"}}
	if err := s.NormalizeRoutes(); err != nil {
		t.Fatal(err)
	}
	cmd := dnsCommand(s)
	if !s.UseTunnelDNS() || !strings.Contains(cmd, "SupplementalMatchDomains * corp.example internal.example\n") ||
		strings.Contains(cmd, "Router") || strings.Contains(cmd, "/IPv4") || strings.Contains(cmd, "OverridePrimary") {
		t.Fatal(cmd)
	}
	s.DynamicSplitIncludeDomains = []string{"", ".", "*"}
	if err := s.NormalizeRoutes(); err != nil || s.UseTunnelDNS() {
		t.Fatal("empty suffix must not capture DNS")
	}
	s.SplitInclude = nil
	if !strings.Contains(dnsCommand(s), "OverridePrimary # 1") {
		t.Fatal("full tunnel lost default route")
	}
}
