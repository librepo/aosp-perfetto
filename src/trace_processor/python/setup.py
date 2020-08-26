from setuptools import setup

setup(
    name='trace_processor',
    namespace_packages=['perfetto'],
    packages=['perfetto'],
    version='0.1.16',
    license='apache-2.0',
    description='Python API for Perfetto\'s Trace Processor',
    package_data={
        'perfetto': ['trace_processor/*.descriptor']
    },
    include_package_data=True,
    author='Perfetto',
    author_email='perfetto-pypi@google.com',
    url='https://perfetto.dev/',
    download_url='https://github.com/google/perfetto/archive/v6.0.tar.gz',
    keywords=['trace processor', 'tracing', 'perfetto'],
    project_urls={
        "Documentation":
            "https://perfetto.dev/docs/analysis/trace-processor#python-api",
        "Code":
            "https://github.com/google/perfetto/tree/master/src/trace_processor/python",
    },
    install_requires=[
        'protobuf',
    ],
    classifiers=[
        'Development Status :: 3 - Alpha',
        'License :: OSI Approved :: Apache Software License',
        "Programming Language :: Python :: 3",
        "Programming Language :: Python :: 3.5",
        "Programming Language :: Python :: 3.6",
        "Programming Language :: Python :: 3.7",
        "Programming Language :: Python :: 3.8",
        "Programming Language :: Python :: 3.9",
    ],
)
