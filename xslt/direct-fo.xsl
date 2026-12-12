<?xml version="1.0" encoding="UTF-8"?>
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:fo="http://www.w3.org/1999/XSL/Format">
  <xsl:mode on-no-match="fail"/>
  <xsl:output method="xml" indent="no"/>
  <xsl:param name="layout-uri" required="yes"/>
  <xsl:param name="style-uri" required="yes"/>
  <xsl:variable name="page" select="doc($layout-uri)/layout/page"/>
  <xsl:variable name="style" select="doc($style-uri)/style"/>
  <xsl:variable name="cell-alignments" select="map {
    'AlignLeft': 'left', 'AlignCenter': 'center', 'AlignRight': 'right'
  }"/>
  <xsl:template match="/">
    <fo:root font-family="{$style/@body-font}, Formewright Unicode" font-size="{$style/@body-size-pt}pt" color="{$style/@text-color}">
      <fo:layout-master-set>
        <fo:simple-page-master master-name="page" page-width="{$page/@width-mm}mm"
          page-height="{$page/@height-mm}mm" margin="{$page/@margin-mm}mm">
          <fo:region-body/>
        </fo:simple-page-master>
      </fo:layout-master-set>
      <xsl:if test="Pandoc/blocks/Header">
        <fo:bookmark-tree>
          <xsl:for-each select="Pandoc/blocks/Header">
            <fo:bookmark internal-destination="{@id}">
              <fo:bookmark-title><xsl:value-of select="."/></fo:bookmark-title>
            </fo:bookmark>
          </xsl:for-each>
        </fo:bookmark-tree>
      </xsl:if>
      <fo:page-sequence master-reference="page">
        <fo:flow flow-name="xsl-region-body">
          <fo:block font-size="22pt" font-weight="bold" color="{$style/@heading-color}" space-after="8pt">
            <xsl:apply-templates select="Pandoc/meta/entry[@key='title']/MetaInlines/node()"/>
          </fo:block>
          <xsl:apply-templates select="Pandoc/blocks/*"/>
        </fo:flow>
      </fo:page-sequence>
    </fo:root>
  </xsl:template>
  <xsl:template match="Header">
    <fo:block id="{@id}" font-size="{max((11, 20 - 2 * number(@level)))}pt" font-weight="bold"
      color="{$style/@heading-color}" keep-with-next.within-page="always" space-before="7pt" space-after="4pt">
      <xsl:apply-templates/>
    </fo:block>
  </xsl:template>
  <xsl:template match="Para|Plain">
    <fo:block space-after="4pt"><xsl:apply-templates/></fo:block>
  </xsl:template>
  <xsl:template match="Figure|Div">
    <fo:block space-after="6pt">
      <xsl:if test="@id"><xsl:attribute name="id" select="@id"/></xsl:if>
      <xsl:apply-templates select="* except Caption"/>
      <xsl:apply-templates select="Caption"/>
    </fo:block>
  </xsl:template>
  <xsl:template match="Caption"><xsl:apply-templates select="*"/></xsl:template>
  <xsl:template match="Image">
    <fo:external-graphic src="url('{@src}')" scaling="uniform">
      <xsl:if test="@width"><xsl:attribute name="content-width" select="@width"/></xsl:if>
      <xsl:if test="@height"><xsl:attribute name="content-height" select="@height"/></xsl:if>
    </fo:external-graphic>
  </xsl:template>
  <xsl:template match="Link">
    <fo:basic-link color="{$style/@link-color}" text-decoration="underline">
      <xsl:choose>
        <xsl:when test="starts-with(@href, '#')">
          <xsl:attribute name="internal-destination" select="substring(@href, 2)"/>
        </xsl:when>
        <xsl:otherwise><xsl:attribute name="external-destination" select="@href"/></xsl:otherwise>
      </xsl:choose>
      <xsl:apply-templates/>
    </fo:basic-link>
  </xsl:template>
  <xsl:template match="Emph"><fo:inline font-style="italic"><xsl:apply-templates/></fo:inline></xsl:template>
  <xsl:template match="Strong"><fo:inline font-weight="bold"><xsl:apply-templates/></fo:inline></xsl:template>
  <xsl:template match="Code"><fo:inline font-family="monospace, Formewright Unicode"><xsl:apply-templates/></fo:inline></xsl:template>
  <xsl:template match="CodeBlock">
    <fo:block font-family="monospace, Formewright Unicode" white-space-collapse="false" linefeed-treatment="preserve"
      white-space-treatment="preserve" space-after="6pt"><xsl:value-of select="."/></fo:block>
  </xsl:template>
  <xsl:template match="BulletList|OrderedList">
    <fo:list-block provisional-distance-between-starts="14pt" provisional-label-separation="3pt">
      <xsl:for-each select="item">
        <fo:list-item>
          <fo:list-item-label end-indent="label-end()"><fo:block>
            <xsl:value-of select="if (parent::BulletList) then '•' else (position() - 1 + number((parent::OrderedList/@start, 1)[1])) || '.'"/>
          </fo:block></fo:list-item-label>
          <fo:list-item-body start-indent="body-start()"><xsl:apply-templates select="*"/></fo:list-item-body>
        </fo:list-item>
      </xsl:for-each>
    </fo:list-block>
  </xsl:template>
  <xsl:template match="Table">
    <xsl:apply-templates select="Caption"/>
    <fo:table table-layout="fixed" width="100%" space-after="6pt">
      <xsl:for-each select="colspecs/ColSpec">
        <fo:table-column
          column-width="{if (number(@col-width) gt 0)
                        then format-number(number(@col-width) * 100, '0.######') || '%'
                        else 'proportional-column-width(1)'}"
          text-align="{($cell-alignments(string(@alignment)), 'start')[1]}"/>
      </xsl:for-each>
      <fo:table-body>
        <xsl:apply-templates select="TableHead/Row|TableBody/header/Row|TableBody/body/Row|TableFoot/Row"/>
      </fo:table-body>
    </fo:table>
  </xsl:template>
  <xsl:template match="Row">
    <fo:table-row><xsl:apply-templates select="Cell"/></fo:table-row>
  </xsl:template>
  <xsl:template match="Cell">
    <fo:table-cell padding="3pt" border="0.4pt solid #999999"
      text-align="{($cell-alignments(string(@alignment)), 'from-table-column()')[1]}">
      <xsl:if test="@col-span"><xsl:attribute name="number-columns-spanned" select="@col-span"/></xsl:if>
      <xsl:if test="@row-span"><xsl:attribute name="number-rows-spanned" select="@row-span"/></xsl:if>
      <xsl:apply-templates select="*"/>
    </fo:table-cell>
  </xsl:template>
  <xsl:template match="BlockQuote"><fo:block start-indent="10pt"><xsl:apply-templates select="*"/></fo:block></xsl:template>
  <xsl:template match="SoftBreak"><xsl:text> </xsl:text></xsl:template>
  <xsl:template match="LineBreak"><fo:inline linefeed-treatment="preserve"><xsl:text>&#10;</xsl:text></fo:inline></xsl:template>
  <xsl:template match="text()"><xsl:value-of select="."/></xsl:template>
</xsl:stylesheet>
