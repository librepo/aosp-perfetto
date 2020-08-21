from distutils.core import setup

setup(
    name='trace_processor',
    packages=['trace_processor'],
    version='0.1.4',
    license='apache-2.0',  # Chose a license from here: https://help.github.com/articles/licensing-a-repository
    description='Python API for Perfetto\'s Trace Processor',
    package_data={
        '': [
            'metrics.descriptor', 'metrics.descriptor.sha1',
            'trace_processor.descriptor', 'trace_processor.descriptor.sha1'
        ]
    },
    include_package_data=True,
    author='Perfetto',
    author_email='perfetto-pypi@google.com',
    url='https://github.com/google/perfetto/tree/master/src/trace_processor/python',
    download_url='https://github.com/google/perfetto/archive/v6.0.tar.gz',
    keywords=['TRACE PROCESSOR', 'TRACING', 'PERFETTO'],
    install_requires=[
        'protobuf',
    ],
    classifiers=[
        'Development Status :: 3 - Alpha',  # Chose either "3 - Alpha", "4 - Beta" or "5 - Production/Stable" as the current state of your package
        'License :: OSI Approved :: Apache Software License',
        'Programming Language :: Python :: 3',  #Specify which pyhton versions that you want to support
        'Programming Language :: Python :: 3.7',
    ],
)
