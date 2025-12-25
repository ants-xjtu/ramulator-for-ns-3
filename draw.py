import pandas as pd
import matplotlib.pyplot as plt
import argparse
import os
import sys

styles = [
    {
        'color': '#a00000',
        'linestyle': '-',
        'marker': 'o',
        'markersize': 5,
        'markerfacecolor': 'None',
    },
    {
        'color': '#00a000',
        'linestyle': '-',
        'marker': 'x',
        'markersize': 5,
        'markerfacecolor': 'None',
    },
    {
        'color': '#5060d0',
        'linestyle': '-',
        'marker': '>',
        'markersize': 5,
    },
    {
        'color': '#f25900',
        'linestyle': '-',
        'marker': '+',
        'markersize': 5,
        'markerfacecolor': 'None',
    },
    {
        'color': '#500050',
        'linestyle': '-',
        'marker': '*',
        'markersize': 5,
    },
    {
        'color': '#0080ff',
        'linestyle': '--',
        'marker': 's',     # 方块
        'markersize': 5,
        'markerfacecolor': 'None',
    },
    {
        'color': '#00cccc',
        'linestyle': '-.',
        'marker': 'd',     # 菱形
        'markersize': 5,
    },
    {
        'color': '#cc00cc',
        'linestyle': ':',
        'marker': '^',     # 三角形（上）
        'markersize': 5,
        'markerfacecolor': 'None',
    }
]

def plot_from_csv(csv_file, x_column, y_columns, title, xlabel, ylabel, output_file, xlim=None, ylim=None):
    """
    从CSV文件读取数据并绘制图表。

    参数:
    csv_file (str): CSV文件路径。
    x_column (str): 用作X轴的列名。
    y_columns (list): 一个或多个用作Y轴的列名。
    title (str): 图表标题。
    xlabel (str): X轴标签。
    ylabel (str): Y轴标签。
    output_file (str): 输出图片的文件名。
    """
    # --- 1. 数据加载与验证 ---
    if not os.path.exists(csv_file):
        print(f"错误: 文件 '{csv_file}' 不存在。")
        sys.exit(1)

    try:
        df = pd.read_csv(csv_file)
    except Exception as e:
        print(f"错误: 读取CSV文件失败: {e}")
        sys.exit(1)

    # 验证指定的列是否存在
    available_columns = df.columns.tolist()
    for col in [x_column] + y_columns:
        if col not in available_columns:
            print(f"错误: 列 '{col}' 在CSV文件中不存在。")
            print(f"可用列为: {available_columns}")
            sys.exit(1)
            
    # ====================== 2. 设置绘图风格 ======================
    # plt.rcParams.update({
    #     "font.size": 14,
    #     "axes.labelsize": 14,
    #     "axes.titlesize": 16,
    #     "lines.linewidth": 2.0,
    #     "lines.markersize": 6,
    #     "axes.grid": True,
    #     "grid.linestyle": "--",
    #     "grid.alpha": 0.4,
    #     "axes.edgecolor": "#333333",
    #     "axes.linewidth": 1.2,
    # })

    fig, ax = plt.subplots(figsize=(12, 7))

    num_styles = len(styles)
    num_points = len(df[x_column])

    # 循环绘制每一条Y轴曲线
    for i, y_col in enumerate(y_columns):
        style = styles[i % num_styles]   # 自动循环使用 styles
        target_markers = 10
        markevery = max(1, num_points // target_markers)
        
        ax.plot(
            df[x_column],
            df[y_col],
            label=y_col,
            markevery=markevery,
            **style
        )

    # --- 3. 图表美化 ---
    # 如果用户未指定标签，则使用列名作为默认值
    ax.set_title(title or f"Plot of {', '.join(y_columns)} vs {x_column}", fontsize=16)
    ax.set_xlabel(xlabel or x_column, fontsize=12)
    ax.set_ylabel(ylabel or "Values", fontsize=12)
    
    ax.legend(title='Sensors') # 显示图例
    plt.xticks(rotation=45, ha="right") # 旋转X轴刻度标签，防止重叠
    plt.tight_layout() # 自动调整布局，防止标签被截断

    # --- 4. 设置坐标轴范围 ---
    if xlim is not None:
        ax.set_xlim(xlim)
    if ylim is not None:
        ax.set_ylim(ylim)

    # --- 4. 保存与显示 ---
    if output_file:
        try:
            plt.savefig(output_file, dpi=300)
            print(f"图表已成功保存至: {output_file}")
        except Exception as e:
            print(f"错误: 保存文件失败: {e}")
    
    plt.show()


if __name__ == "__main__":
    # --- 5. 命令行参数解析 ---
    parser = argparse.ArgumentParser(
        description="一个根据CSV文件内容绘图的通用Python脚本。",
        formatter_class=argparse.RawTextHelpFormatter
    )
    
    parser.add_argument("-i", "--input", required=True, help="要读取的CSV文件路径。")
    parser.add_argument("-x", "--x_column", required=True, help="用作X轴的列名。")
    parser.add_argument("-y", "--y_columns", required=True, nargs='+', help="一个或多个用作Y轴的列名 (用空格分隔)。")
    parser.add_argument("-t", "--title", help="图表的自定义标题。")
    parser.add_argument("-xl", "--xlabel", help="X轴的自定义标签。")
    parser.add_argument("-yl", "--ylabel", help="Y轴的自定义标签。")
    parser.add_argument("-o", "--output", help="将图表保存为图片文件 (例如: 'my_plot.png')。")

    # 设置 X 和 Y 轴范围
    parser.add_argument("--xlim", nargs=2, type=float, metavar=('XMIN', 'XMAX'),
                        help="设置 X 轴范围，例如: --xlim 0 100")
    parser.add_argument("--ylim", nargs=2, type=float, metavar=('YMIN', 'YMAX'),
                        help="设置 Y 轴范围，例如: --ylim 0 50")

    args = parser.parse_args()

    plot_from_csv(
        csv_file=args.input,
        x_column=args.x_column,
        y_columns=args.y_columns,
        title=args.title,
        xlabel=args.xlabel,
        ylabel=args.ylabel,
        output_file=args.output,
        xlim=tuple(args.xlim) if args.xlim else None,
        ylim=tuple(args.ylim) if args.ylim else None
    )