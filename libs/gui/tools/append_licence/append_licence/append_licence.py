import sys
from .interface import *
import click


class append_licence:
    def __init__(self):
        pass


@click.group()
@click.version_option()
def main():
    pass

def __append(dirPath:str, licenceFilePath:str):
    
    if not os.path.exists(dirPath):
        print(f'{dirPath} does not exist.')
        return
    
    dir = Directory()
    result = dir.WalkAllFilesFullPath(dirPath)
    
    cfile = []
    for item in result:
        if str(item).endswith('.c') or str(item).endswith('.h'):
            cfile.append(item)
    # print(cfile)
    
    if not os.path.exists(licenceFilePath):
        print(f'{licenceFilePath} does not exist.')
        return
    
    licenceStr = []
    with open(licenceFilePath, 'r') as licence:
        licenceStr = licence.readlines()
    # print(licenceStr)
    
    for file in cfile:
        print(f'append licence for {file} ...')
        context = []
        
        with open(file, 'r') as f:
            for line in licenceStr:
                context.append(line)
            
            context.append('\n\n')
            
            for line in f.readlines():
                context.append(line)
        
        with open(file, 'w') as f:            
            f.writelines(context)


@main.command()
@click.option('--dir', required= True, help='要添加 licence 的目录')
@click.option('--licence', required=True, help='licence file')
def append(dir, licence):
    __append(dir, licence)

#endregion