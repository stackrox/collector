package suites

import (
	"os"
	"path/filepath"

	"github.com/stackrox/collector/integration-tests/pkg/collector"
)

// startCollectorWithResolvedExePath starts collector with a runtime config
// file that enables reporting of the kernel-resolved executable path, and
// returns the host path of that config file for cleanup.
func (s *IntegrationTestSuiteBase) startCollectorWithResolvedExePath(configName string) string {
	s.createDirectory(runtimeConfigDir)
	hostPath := filepath.Join(runtimeConfigDir, configName)
	err := os.WriteFile(hostPath, []byte("processes:\n  enableResolvedExePath: true\n"), 0666)
	s.Require().NoError(err)

	options := collector.StartupOptions{
		Env: map[string]string{
			"ROX_COLLECTOR_CONFIG_PATH": filepath.Join("/etc/stackrox", configName),
		},
	}
	s.StartCollector(false, &options)

	return hostPath
}
