package session

import (
	"fmt"
	"net"
	"net/netip"
	"regexp"
	"strings"

	"sslcon/utils"
)

// 网关既可能下发 CIDR，也可能下发点分掩码。无效掩码不能被当成 /0。
func (s *ConnSession) NormalizeRoutes() error {
	for _, routes := range [][]string{s.SplitInclude, s.SplitExclude} {
		for i, rule := range routes {
			prefix, err := netip.ParsePrefix(rule)
			if err != nil {
				addr, mask, _ := strings.Cut(rule, "/")
				bits, size := net.IPMask(net.ParseIP(mask).To4()).Size()
				if size != 32 {
					return fmt.Errorf("invalid gateway route %q", rule)
				}
				prefix, err = netip.ParsePrefix(fmt.Sprintf("%s/%d", addr, bits))
			}
			if err != nil || !prefix.Addr().Is4() {
				return fmt.Errorf("invalid gateway route %q", rule)
			}
			routes[i] = prefix.Masked().Addr().String() + "/" + net.IP(net.CIDRMask(prefix.Bits(), 32)).String()
		}
	}
	// 同一份后缀同时用于系统 DNS 和隧道匹配，空后缀不能接管所有查询。
	s.DynamicSplitIncludeDomains = cleanDomains(s.DynamicSplitIncludeDomains)
	s.DynamicSplitExcludeDomains = cleanDomains(s.DynamicSplitExcludeDomains)
	s.DynamicSplitTunneling = len(s.DynamicSplitIncludeDomains)+len(s.DynamicSplitExcludeDomains) > 0
	return nil
}

var dnsSuffix = regexp.MustCompile(`^[a-z0-9_-]+([.][a-z0-9_-]+)*$`)

func cleanDomains(domains []string) []string {
	result := domains[:0]
	for _, value := range domains {
		name := strings.Trim(strings.TrimPrefix(strings.ToLower(strings.TrimSpace(value)), "*."), ".")
		if dnsSuffix.MatchString(name) {
			result = append(result, name)
		}
	}
	return result
}

// 分流时仅包含域名需要隧道 DNS，排除域名沿用原有解析器和出口。
func (s *ConnSession) UseTunnelDNS() bool {
	return len(s.DNS) > 0 && (len(s.SplitInclude) == 0 || len(s.DynamicSplitIncludeDomains) > 0)
}

// 只有原本会进入 MistBridge 的地址才需要额外的排除路由。
func (s *ConnSession) NeedsExcludeRoute(ip net.IP) bool {
	if len(s.SplitInclude) == 0 {
		return true
	}
	for _, rule := range s.SplitInclude {
		_, network, err := net.ParseCIDR(utils.IpMaskToCIDR(rule))
		if err == nil && network.Contains(ip) {
			return true
		}
	}
	return false
}

// 按完整 DNS 标签匹配，避免 example.com 误命中 notexample.com。
func MatchDomain(domains []string, query string) bool {
	query = strings.ToLower(strings.TrimSuffix(query, "."))
	for _, name := range domains {
		name = strings.ToLower(strings.TrimPrefix(name, "."))
		if name != "" && (query == name || strings.HasSuffix(query, "."+name)) {
			return true
		}
	}
	return false
}
