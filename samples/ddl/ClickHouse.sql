-- ==================================================
-- 模型：零售数据中台示例    作者：Data Model Management Tool
-- 目标数据库：ClickHouse    Schema：dw
-- ==================================================

-- 区域：贴源层（ODS）
DROP TABLE IF EXISTS dw.ods_order;

CREATE TABLE IF NOT EXISTS dw.ods_order (
  order_id Int64 NOT NULL COMMENT '订单唯一标识',
  customer_id Int64 NOT NULL COMMENT '客户唯一标识',
  product_id Int64 NOT NULL COMMENT '商品唯一标识',
  order_amt Decimal(18,2) COMMENT '订单成交金额',
  order_time DateTime COMMENT '下单时间',
  source_sys String COMMENT '来源业务系统'
)
ENGINE = MergeTree()
ORDER BY (order_id)
COMMENT '订单业务系统贴源表';

-- 数据目录由 storage_policy 管理，建议基路径: /data/warehouse/ods/ods_order
DROP TABLE IF EXISTS dw.ods_customer;

CREATE TABLE IF NOT EXISTS dw.ods_customer (
  customer_id Int64 NOT NULL COMMENT '客户唯一标识',
  customer_name String NOT NULL COMMENT '客户姓名',
  mobile String COMMENT '联系电话',
  city String COMMENT '所在城市',
  register_date Date COMMENT '客户注册日期'
)
ENGINE = MergeTree()
ORDER BY (customer_id)
COMMENT '客户业务系统贴源表';

-- 区域：明细层（DWD）
DROP TABLE IF EXISTS dw.dwd_customer;

CREATE TABLE IF NOT EXISTS dw.dwd_customer (
  customer_id Int64 NOT NULL COMMENT '客户唯一标识',
  customer_name String NOT NULL COMMENT '客户姓名',
  customer_level String COMMENT '客户等级',
  city String COMMENT '所在城市',
  register_date Date COMMENT '客户注册日期'
)
ENGINE = MergeTree()
ORDER BY (customer_id)
COMMENT '客户维度明细数据';
DROP TABLE IF EXISTS dw.dwd_order;

CREATE TABLE IF NOT EXISTS dw.dwd_order (
  order_id Int64 NOT NULL COMMENT '订单唯一标识',
  customer_id Int64 NOT NULL COMMENT '关联客户',
  product_id Int64 NOT NULL COMMENT '关联商品',
  order_amt Decimal(18,2) COMMENT '订单成交金额',
  discount_amt Decimal(18,2) COMMENT '优惠金额',
  order_time DateTime COMMENT '下单时间'
)
ENGINE = MergeTree()
ORDER BY (order_id)
COMMENT '订单交易明细事实';
DROP TABLE IF EXISTS dw.dwd_product;

CREATE TABLE IF NOT EXISTS dw.dwd_product (
  product_id Int64 NOT NULL COMMENT '商品唯一标识',
  product_name String NOT NULL COMMENT '商品名称',
  category String COMMENT '商品分类',
  unit_price Decimal(18,2) COMMENT '商品单价'
)
ENGINE = MergeTree()
ORDER BY (product_id)
COMMENT '商品维度明细数据';

-- 区域：汇总层（DWS）
DROP TABLE IF EXISTS dw.dws_customer_sales;

CREATE TABLE IF NOT EXISTS dw.dws_customer_sales (
  customer_id Int64 NOT NULL COMMENT '客户唯一标识',
  customer_name String NOT NULL COMMENT '客户姓名',
  order_cnt Int64 COMMENT '累计订单数量',
  total_amt Decimal(18,2) COMMENT '累计销售金额',
  avg_amt Decimal(18,2) COMMENT '笔均销售金额',
  last_order_date Date COMMENT '最近一次下单日期'
)
ENGINE = MergeTree()
ORDER BY (customer_id)
COMMENT '按客户粒度的销售汇总';

-- 数据目录由 storage_policy 管理，建议基路径: /data/warehouse/dws/dws_customer_sales
DROP TABLE IF EXISTS dw.dws_product_sales;

CREATE TABLE IF NOT EXISTS dw.dws_product_sales (
  product_id Int64 NOT NULL COMMENT '商品唯一标识',
  product_name String NOT NULL COMMENT '商品名称',
  sale_qty Int64 COMMENT '累计销售数量',
  sale_amt Decimal(18,2) COMMENT '累计销售金额',
  stat_date Date COMMENT '统计业务日期'
)
ENGINE = MergeTree()
ORDER BY (product_id)
COMMENT '按商品粒度的销售汇总';

-- 数据目录由 storage_policy 管理，建议基路径: /data/warehouse/dws/dws_product_sales

-- 区域：应用层（ADS）
DROP TABLE IF EXISTS dw.ads_sales_overview;

CREATE TABLE IF NOT EXISTS dw.ads_sales_overview (
  stat_date Date NOT NULL COMMENT '统计业务日期',
  channel String NOT NULL COMMENT '销售渠道',
  order_cnt Int64 COMMENT '订单数量',
  gmv Decimal(18,2) COMMENT '成交总额'
)
ENGINE = MergeTree()
ORDER BY (stat_date, channel)
COMMENT '管理驾驶舱销售总览';
DROP TABLE IF EXISTS dw.ads_customer_rank;

CREATE TABLE IF NOT EXISTS dw.ads_customer_rank (
  customer_id Int64 NOT NULL COMMENT '客户唯一标识',
  customer_name String NOT NULL COMMENT '客户姓名',
  total_amt Decimal(18,2) COMMENT '累计销售金额',
  rank_no Int32 COMMENT '价值排名'
)
ENGINE = MergeTree()
ORDER BY (customer_id)
COMMENT '客户价值排行榜';

-- N:M 桥接表
DROP TABLE IF EXISTS dw.dwd_order_dwd_product_rel;

CREATE TABLE IF NOT EXISTS dw.dwd_order_dwd_product_rel (
  dwd_order_id Int64 NOT NULL COMMENT '订单明细 主键',
  dwd_product_id Int64 NOT NULL COMMENT '商品明细 主键'
)
ENGINE = MergeTree()
ORDER BY (dwd_order_id, dwd_product_id)
COMMENT 'N:M 关系桥接表：订单明细 ↔ 商品明细';

-- 脚本结束
