import os

class Directory():
    slash = '\\'
    
    def __init__(self, *args):
        if os.name == 'posix':
            self.slash = '/'
        elif os.name == 'nt':
            self.slash = '\\'
        super(Directory, self).__init__(*args)
    
    def ClearMakeDirectory(self, path:str):
        """不管目录存在与否，都重新创建目录。存在时清空目录内容"""
        if os.path.exists(path):
            os.system('rm -rf ' + path)
        os.makedirs(path, exist_ok= True)

    def MakeDirectory(self, path:str):
        """如果目录不存在，则创建"""
        if not os.path.exists(path):
            os.makedirs(path, exist_ok= True)

    def WalkAllFiles(self, path:str) -> list:
        """
        返回目录中所有文件名称，但不包含路径
        """
        
        result = []

        for root, dirs, files in os.walk(path):
            for file in files:
                result.append(file)
        return result
    
    def WalkAllFilesFullPath(self, path:str) -> list:
        """
        返回目录中所有文件的路径
        """

        result = []

        for root, dirs, files in os.walk(path):
            for file in files:
                if root.endswith(self.slash):
                    result.append(root + file)
                else:
                    result.append(f'{root}{self.slash}{file}')
        return result
    
    def WalkAllPath(self, path:str) -> list[str]:
        """
        返回目录中所有路径
        """

        result = []
        for root, dirs, files in os.walk(path):
            for dir in dirs:
                result.append(f'{root}{self.slash}{dir}')
        return result
    

dir = Directory()
dir.ClearMakeDirectory('output')

icons = dir.WalkAllFiles('icons')
for item in icons:
    os.system(f'yarn conv -c ARGB8888 ./icons/{item} -f')

os.system('mv *.c ./output')

# 以下内容为 apinux 项目特有的操作
os.system('mv ./output/*.c ../../framework/icons/BOE-icons/')


def __gen_icons_const_variables():
    dir = Directory()
    
    iconNames = []
    cfiles = dir.WalkAllFiles('../../framework/icons/BOE-icons/')
    for item in cfiles:
        constName = str(item).replace('-', '_')[:-2]
        iconNames.append(f'extern const sinxos_image_dsc_t {constName};\n')
    return iconNames

def gen_icons_h():
    result = []
    result.append('#ifndef C983481A_FFEE_4CD2_80E3_3FA504765447\n')
    result.append('#define C983481A_FFEE_4CD2_80E3_3FA504765447\n\n')
    result.append('#include "core/core.h"\n\n')
    result.append('// BOE icons\n')
    iconNames = __gen_icons_const_variables()
    result += iconNames
    result.append('\n#endif /* C983481A_FFEE_4CD2_80E3_3FA504765447 */')
    
    with open('../../framework/icons/icons.h', 'w') as f:
        f.writelines(result)
        

gen_icons_h()