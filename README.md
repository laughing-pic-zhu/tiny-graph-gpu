# tiny-graph-gpu

- 64-color.gpl 64色的调色文件，用于gimp色板中添加自定义色板
- transform.py将图片转成二进制文件
- writeData.ino将二进制文件写入at28c256的核心逻辑，接受数据，并写入at28c256，每次写入完成之后在且为读模式验证
- send_bin.py 负责通信，打开串口将32kb的数据分块每块256字节的方式传输数据