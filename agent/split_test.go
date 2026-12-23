package session

import (
	"net"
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
		s.DynamicSplitExcludeDomains = []string{"openai.com", "chatgpt.com"}
		if err := s.NormalizeRoutes(); err != nil || s.UseTunnelDNS() ||
			s.NeedsExcludeRoute(net.ParseIP("203.0.113.10")) || !s.NeedsExcludeRoute(net.ParseIP("192.0.2.1")) {
			t.Fatal("excluded public domains must retain the existing resolver and route")
		}
		s.DynamicSplitIncludeDomains = []string{"example.com"}
		if !s.UseTunnelDNS() || !MatchDomain([]string{"example.com"}, "a.Example.com.") || MatchDomain([]string{"example.com"}, "notexample.com") {
			t.Fatal("dynamic DNS policy lost")
		}
		s.SplitInclude = nil
		s.DynamicSplitIncludeDomains = nil
		if !s.UseTunnelDNS() || !s.NeedsExcludeRoute(net.ParseIP("203.0.113.10")) {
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
