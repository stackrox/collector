package types

import (
	"gopkg.in/yaml.v3"
)

type ExternalIpsConfig struct {
	Enabled string `yaml:"enabled,omitempty"`
}

type NetworkConfig struct {
	ExternalIps ExternalIpsConfig `yaml:"externalIps"`
}

type ProcessesConfig struct {
	EnableResolvedExePath bool `yaml:"enableResolvedExePath"`
}

type RuntimeConfig struct {
	Networking NetworkConfig   `yaml:"networking"`
	Processes  ProcessesConfig `yaml:"processes"`
}

// e.g.
//    runtimeConfig := types.RuntimeConfig {
//        Networking: types.NetworkConfig {
//            ExternalIps: types.ExternalIpsConfig {
//                Enabled: "ENABLED"
//            },
//        },
//    }

func (n *RuntimeConfig) Equal(other RuntimeConfig) bool {
	return n.Networking.ExternalIps.Enabled == other.Networking.ExternalIps.Enabled
}

func (n *RuntimeConfig) GetRuntimeConfigStr() (string, error) {
	yamlBytes, err := yaml.Marshal(n)

	if err != nil {
		return "", err
	}

	return string(yamlBytes), err
}
