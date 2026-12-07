from setuptools import setup,find_packages

setup(name='append_licence',
      version='1.0',
      author='zhanhui.lu',
      author_email='luzhanhui@boe.com.cn',
      description='append_licence, Append licence to the header of every code file.',
      py_modules=['append_licence.append_licence', 'append_licence.interface'],
      packages=['append_licence.common'],
      install_requires=[
                        'click>=8.1.3',
                        ],
      entry_points={
      'console_scripts': [
            'append_licence = append_licence.append_licence:main'
        ]
      }
)
