import os

if os.name == 'posix':
    os.system('sudo pip uninstall append_licence -y')
    os.system('python3 setup.py bdist_wheel')
    os.system('sudo pip install dist/append_licence-1.0-py3-none-any.whl')
    os.system('rm -rf ./build ./append_licence.egg-info ./append_licence/append_licence.egg-info ./dist')
elif os.name == 'nt':
    import shutil
    os.system('pip uninstall append_licence -y')
    os.system('python setup.py bdist_wheel')
    os.system('pip install dist/append_licence-1.0-py3-none-any.whl')
    shutil.rmtree('./build')
    shutil.rmtree('./append_licence.egg-info')
    shutil.rmtree('./dist')