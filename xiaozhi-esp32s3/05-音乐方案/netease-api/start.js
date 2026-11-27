// 网易云非官方 API 启动脚本
// 流程：① 确保临时目录存在 anonymous_token ② 注册匿名账号获取 MUSIC_A ③ 启动 HTTP 服务
// 绑定 0.0.0.0:3000，使同一局域网（电脑热点）下的 ESP32 设备可访问；关闭版本检查避免卡住
const fs = require('fs')
const path = require('path')
const os = require('os')
const tmpPath = os.tmpdir()
const tokenPath = path.resolve(tmpPath, 'anonymous_token')
const generateConfig = require('NeteaseCloudMusicApi/generateConfig.js')
const { serveNcmApi } = require('NeteaseCloudMusicApi/server.js')

async function start() {
  // ① 没有 token 文件则先建空文件，避免 request.js 读取时报 ENOENT
  if (!fs.existsSync(tokenPath)) {
    fs.writeFileSync(tokenPath, '', 'utf-8')
  }
  // ② 注册匿名账号，把真实 MUSIC_A 写入 token 文件（失败不致命，空 token 也能启动）
  await generateConfig()
  // ③ 启动服务，监听所有网卡
  await serveNcmApi({
    port: 3000,
    host: '0.0.0.0',
    checkVersion: false,
  })
  console.log('[netease-api] 服务已启动，监听 0.0.0.0:3000')
}

start().catch((err) => {
  console.error('[netease-api] 启动失败:', err)
  process.exit(1)
})
