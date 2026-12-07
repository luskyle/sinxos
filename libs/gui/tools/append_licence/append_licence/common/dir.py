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