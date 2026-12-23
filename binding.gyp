{
    'variables': {
        'driver%': 'hidraw',
        'build_libusb%': '0',
        'node_hid_no_pkg_config%': '0'
    },
    'targets': [
        {
            'target_name': 'hidhandle',
            'sources': [
                'src/export.cc',
                'src/generic_hid.cc',
                'src/hidhandle.cc',
                'src/hmi/hmi_core.cc',
                'src/hmi/hmi_hid.cc',
                'src/hmi/hmi_packet.cc',
                'src/hmi/list.c'
            ],
            'dependencies': ['hidapi'],
            'defines': [
                'NAPI_VERSION=8',
                '_LARGEFILE_SOURCE',
                '_FILE_OFFSET_BITS=64',
            ],
            'conditions': [
                [ 'OS=="mac"', {
                    'xcode_settings': {
                        'CLANG_CXX_LIBRARY': 'libc++',
                        'CLANG_CXX_LANGUAGE_STANDARD': 'c++17',
                        'MACOSX_DEPLOYMENT_TARGET': '11.0',
                        'GCC_ENABLE_CPP_EXCEPTIONS': 'YES',
                        'OTHER_LDFLAGS': [
                            '-framework IOKit',
                            '-framework CoreFoundation'
                        ],
                    }
                }], # OS==mac
                [ 'OS=="linux"', {
                    'conditions': [
                        [ 'driver=="hidraw"', {
                            'libraries': ['-ludev']
                        }],
                        [ 'driver=="libusb"', {
                            'libraries': ['-lusb-1.0']
                        }]
                    ],
                }], # OS==linux
                [ 'OS=="freebsd"', {
                    'libraries': ['-lusb']
                }], # OS==freebsd
                [ 'OS=="win"', {
                    'msvs_settings': {
                        'VCCLCompilerTool': {
                            'ExceptionHandling': '2', # /EHsc
                            'AdditionalOptions': [ '/std:c++17' ],
                            'DisableSpecificWarnings': [ '4290', '4530', '4267' ],
                        },
                        'VCLinkerTool': {
                            'AdditionalDependencies': ['setupapi.lib']
                        }
                    }
                }] # OS==win
            ],
            'cflags!': ['-ansi', '-fno-exceptions'],
            'cflags_cc!': ['-fno-exceptions'],
            'cflags': ['-g', '-fexceptions'],
            'cflags_cc': ['-g', '-fexceptions', '-std=c++17']
        }, # target hidhandle

        {
            'target_name': 'hidapi',
            'type': 'static_library',
            'conditions': [
                [ 'OS=="mac"', {
                    'sources': [ 'hidapi/mac/hid.c' ],
                    'include_dirs': [ 'hidapi/mac' ],
                    'xcode_settings': {
                        'OTHER_CFLAGS': ['-Wno-sign-compare', '-Wno-deprecated-declarations'],
                        'MACOSX_DEPLOYMENT_TARGET': '11.0',
                    }
                }],
                [ 'OS=="freebsd"', {
                    'sources': [ 'hidapi/libusb/hid.c' ],
                    'include_dirs': [ 'hidapi/libusb' ],
                }],
                [ 'OS=="linux"', {
                    'conditions': [
                        [ 'driver=="hidraw"', {
                            'sources': [ 'hidapi/linux/hid.c' ]
                        }],
                        [ 'driver=="libusb"', {
                            'sources': [ 'hidapi/libusb/hid.c' ],
                            'include_dirs': [ 'hidapi/libusb' ],
                            'conditions': [
                                ['node_hid_no_pkg_config != 1', {
                                    'include_dirs+': ['<!@(pkg-config libusb-1.0 --cflags-only-I | sed s/-I//g)']
                                }]
                            ]
                        }]
                    ]
                }],
                [ 'OS=="win"', {
                    'sources': [ 'hidapi/windows/hid.c' ],
                    'include_dirs': [ 'hidapi/windows' ],
                    'msvs_settings': {
                        'VCCLCompilerTool': {
                            'ExceptionHandling': '2', # /EHsc
                            'DisableSpecificWarnings': [ '4290', '4530', '4267' ],
                        },
                        'VCLinkerTool': {
                            'AdditionalDependencies': ['setupapi.lib']
                        }
                    }
                }]
            ],
            'direct_dependent_settings': {
                'include_dirs': [
                    'hidapi/hidapi',
                    "<!@(node -p \"require('node-addon-api').include\")"
                ],
                'defines': [
                    'HID_API_NO_EXPORT_DEFINE',
                ],
            },
            'include_dirs': ['hidapi/hidapi'],
            'defines': [
                'HID_API_NO_EXPORT_DEFINE',
                '_LARGEFILE_SOURCE',
                '_FILE_OFFSET_BITS=64',
            ],
            'cflags': ['-g'],
            'cflags!': ['-ansi']
        }, # target hidapi
    ],
    'conditions': [
        [ 'OS=="linux" and build_libusb=="1"', {
            'targets': [
                {
                    'target_name': 'hidhandle_libusb',
                    'sources': [
                        'src/export.cc',
                        'src/generic_hid.cc',
                        'src/hidhandle.cc',
                        'src/hmi/hmi_core.cc',
                        'src/hmi/hmi_hid.cc',
                        'src/hmi/hmi_packet.cc',
                        'src/hmi/list.c'
                    ],
                    'dependencies': ['hidapi-linux-libusb'],
                    'defines': [
                        'NAPI_VERSION=8',
                        '_LARGEFILE_SOURCE',
                        '_FILE_OFFSET_BITS=64',
                    ],
                    'libraries': [
                        '-lusb-1.0'
                    ],
                    'cflags!': ['-ansi', '-fno-exceptions'],
                    'cflags_cc!': ['-fno-exceptions'],
                    'cflags': ['-g', '-fexceptions'],
                    'cflags_cc': ['-g', '-fexceptions', '-std=c++17']
                }, # target 'hidhandle_libusb'

                {
                    'target_name': 'hidapi-linux-libusb',
                    'type': 'static_library',
                    'sources': [ 'hidapi/libusb/hid.c' ],
                    'include_dirs': [
                        'hidapi/hidapi',
                        'hidapi/libusb',
                    ],
                    'conditions': [
                        ['node_hid_no_pkg_config != 1', {
                            'include_dirs+': ['<!@(pkg-config libusb-1.0 --cflags-only-I | sed s/-I//g)']
                        }]
                    ],
                    'direct_dependent_settings': {
                        'include_dirs': [
                            'hidapi/hidapi',
                            "<!@(node -p \"require('node-addon-api').include\")"
                        ],
                        'defines': [
                            'HID_API_NO_EXPORT_DEFINE',
                        ],
                    },
                    'defines': [
                        'HID_API_NO_EXPORT_DEFINE',
                        '_LARGEFILE_SOURCE',
                        '_FILE_OFFSET_BITS=64',
                    ],
                    'cflags': ['-g'],
                    'cflags!': ['-ansi']
                }, # target 'hidapi-linux-libusb'
            ] # targets linux libusb
        }], # OS==linux and build_libusb==1
    ] # conditions
}
