package collector

import (
	"os"

	"github.com/stackrox/collector/integration-tests/pkg/types"
)

const (
	RuntimeConfigDir  = "/tmp/collector-test"
	RuntimeConfigFile = RuntimeConfigDir + "/runtime_config.yaml"
)

func WriteRuntimeConfig(config types.RuntimeConfig) error {
	configStr, err := config.GetRuntimeConfigStr()
	if err != nil {
		return err
	}
	return WriteRuntimeConfigFile(configStr)
}

func WriteRuntimeConfigFile(configStr string) error {
	if err := os.MkdirAll(RuntimeConfigDir, os.ModePerm); err != nil {
		return err
	}
	return os.WriteFile(RuntimeConfigFile, []byte(configStr), 0666)
}
