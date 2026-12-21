package session

import (
	"net/http"
	"testing"

	"sslcon/utils"
)

func TestGatewayRoutes(t *testing.T) {
	for _, route := range []string{"192.0.0.0/8", "192.0.0.0/255.0.0.0"} {
		h := http.Header{}
		h.Add("X-CSTP-Split-Include", route)
		h.Add("X-CSTP-Split-Exclude", "192.168.0.0/16")
		h.Add("X-CSTP-DNS", "10.0.0.53")
		s := new(Session).NewConnSession(&h)
		if err := s.NormalizeRoutes(); err != nil {
			t.Fatal(err)
		}
		if utils.IpMaskToCIDR(s.SplitInclude[0]) != "192.0.0.0/8" ||
			utils.IpMaskToCIDR(s.SplitExclude[0]) != "192.168.0.0/16" || s.UseTunnelDNS() {
			t.Fatal("unexpected static split policy")
		}
		s.DynamicSplitTunneling = true
		if !s.UseTunnelDNS() || !MatchDomain([]string{"example.com"}, "a.Example.com.") || MatchDomain([]string{"example.com"}, "notexample.com") {
			t.Fatal("dynamic DNS policy lost")
		}
		s.SplitInclude = nil
		s.DynamicSplitTunneling = false
		if !s.UseTunnelDNS() {
			t.Fatal("full tunnel DNS lost")
		}
	}
}

func TestInvalidMask(t *testing.T) {
	for _, route := range []string{"", "192.0.0.0/33", "192.0.0.0/255.0.255.0", "invalid/8"} {
		s := ConnSession{SplitInclude: []string{route}}
		if s.NormalizeRoutes() == nil {
			t.Fatalf("accepted %q", route)
		}
	}
}
