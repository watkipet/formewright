<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
  xmlns:xs="http://www.w3.org/2001/XMLSchema" xmlns:svg="http://www.w3.org/2000/svg"
  xmlns:xlink="http://www.w3.org/1999/xlink" exclude-result-prefixes="#all">
  <xsl:output method="xml" indent="no"/>
  <xsl:param name="content-uri" as="xs:string" required="yes"/>
  <xsl:param name="style-uri" as="xs:string" required="yes"/>
  <xsl:param name="asset-uri" as="xs:string" required="yes"/>
  <xsl:template match="/">
    <xsl:variable name="layout" select="layout[@mode='fixed'][normalize-space(@title)]"/>
    <xsl:variable name="content" select="doc($content-uri)/content"/>
    <xsl:variable name="style" select="doc($style-uri)/style"/>
    <xsl:variable name="pages" select="$layout/page"/>
    <xsl:variable name="runs" select="$content/run"/>
    <xsl:variable name="places" select="$pages//place"/>
    <xsl:variable name="faces" select="$style/face"/>
    <xsl:if test="empty($pages) or not($style and $content)
      or count(distinct-values($pages/@id)) ne count($pages)
      or count(distinct-values($runs/@id)) ne count($runs)
      or count(distinct-values($faces/@id)) ne count($faces)
      or $faces[not(matches(@color, '^#[0-9a-fA-F]{3,8}$'))
                or not(@size castable as xs:decimal)]
      or not(deep-equal(sort($runs/@id ! string()), sort($places/@ref ! string())))
      or $places[not(@face = $faces/@id)]">
      <xsl:message terminate="yes">Invalid fixed-page document, identifiers, placements or style references.</xsl:message>
    </xsl:if>
    <xsl:for-each select="$pages">
      <xsl:if test="not(matches(@id, '^[A-Za-z_][A-Za-z0-9_.-]*$'))
        or not(@width castable as xs:decimal and @height castable as xs:decimal)
        or @width &lt;= 0 or @height &lt;= 0">
        <xsl:message terminate="yes">Invalid fixed page: <xsl:value-of select="@id"/>.</xsl:message>
      </xsl:if>
    </xsl:for-each>
    <xsl:variable name="staged" select="uri-collection($asset-uri || '?recurse=no')"/>
    <xsl:for-each select="$pages//svg:image">
      <xsl:if test="not(matches(@xlink:href, '^assets/[A-Za-z0-9_-][A-Za-z0-9_.-]*\.(png|jpeg|jpg)$'))
        or not(resolve-uri(substring-after(@xlink:href, 'assets/'), $asset-uri) = $staged)">
        <xsl:message terminate="yes">Missing or unsupported fixed-page artwork: <xsl:value-of select="@xlink:href"/>.</xsl:message>
      </xsl:if>
    </xsl:for-each>
    <publication title="{$layout/@title}">
      <xsl:copy-of select="$layout, $style, $content"/>
    </publication>
  </xsl:template>
</xsl:stylesheet>
